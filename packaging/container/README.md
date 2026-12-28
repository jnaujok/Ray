# Ray in containers

A container image of Ray's render engine (`rayengine --serve`) and command-line renderer
(`raythrower`), and what it takes to run a farm of them that grows and shrinks by itself: on one
machine with Docker, on any Kubernetes cluster (Amazon EKS among them), or on Amazon ECS with no
cluster to look after.

| File | For |
|------|-----|
| [`Dockerfile`](Dockerfile) | The image, about 90 MB, on Ubuntu 24.04 |
| [`compose.yaml`](compose.yaml) | A farm on one machine, to try it |
| [`kubernetes/`](kubernetes) | The engines, their name, autoscaling and network rules; `render.sh` renders on them |
| [`aws/ray-farm.yaml`](aws/ray-farm.yaml) | CloudFormation: the engines on ECS with Fargate, autoscaling, and a task that renders a scene from S3 |

Engines trace on the CPU, so none of this needs machines with graphics cards.

## The image and the key

```sh
docker build -f packaging/container/Dockerfile -t ray-engine .      # from the repository's root
docker run --rm ray-engine sh -c 'rayengine --make-key /tmp/key >&2 && cat /tmp/key' > farm.key
chmod 600 farm.key
```

The image holds no [farm key](../../rayengine/README.md#the-farm-key). An engine is given one when it
starts, in one of three ways, and without it takes no work from outside its own container:

- a file that `RAY_FARM_KEY` names, such as a mounted Kubernetes Secret (not one every user can read);
- a file at `/run/secrets/ray_farm_key`, where Docker puts a secret of that name;
- the key's text in `RAY_FARM_KEY_TEXT`, for services that hand secrets over as variables. It is
  moved to a file only the engine can read, and taken out of its environment.

The key says who may send work. It doesn't encrypt scenes or pictures, so keep the farm on a private
network, as the files here do, and never open port 7997 to the internet.

## How a render finds the engines

`raythrower --farm` finds engines by asking the local network, which doesn't reach into a cluster. In
its place, `dns:<name>` (in an `--engines` file or in `RAY_ENGINES`) uses the engine at **every**
address a name has, and looks the name up again every 3 seconds: engines the autoscaler adds join a
render that is going on, and those it takes away are forgotten after a minute. Tiles that a lost
engine had are traced by others. The picture is the same whatever comes and goes.

The master (`raythrower`) must reach the engines' own addresses, so it runs beside them, in the
cluster or the VPC. Each setup below has a way to do that. It must be of the engines' version; running
it from the same image sees to that, and also to the picture being byte for byte what one machine
running the image would make.

## On one machine

```sh
cd packaging/container
export RAY_FARM_KEY_TEXT=$(cat ../../farm.key)
docker compose up -d --scale engine=3                               # RAY_ENGINE_CPUS each (2)
raythrower ../../scenes/torture_test.ray --save scene.ray           # a scene with its files in it
docker compose run --rm -T render < scene.ray > image.png
docker compose --profile render down
```

## On Kubernetes

Put the image where the cluster can pull it, and its name in
[`kubernetes/kustomization.yaml`](kubernetes/kustomization.yaml) (`newName` and `newTag`). Then:

```sh
kubectl create namespace ray-farm
kubectl -n ray-farm create secret generic ray-farm-key --from-file=farm.key
kubectl apply -k packaging/container/kubernetes
packaging/container/kubernetes/render.sh scenes/torture_test.ray image.png --aa stratified:grid=4
```

`render.sh` starts a pod of the same image for the master, sends it the scene, and brings the picture
back. Arguments after the picture are `raythrower`'s.

- **Scaling.** The HorizontalPodAutoscaler goes from 1 engine to 8 (`maxReplicas`). A busy engine uses
  all its CPU and an idle one none, so the farm doubles about every 15 to 30 seconds while a render is
  going, and goes back 5 minutes after. It needs the metrics server, which most clusters have (on EKS, an add-on). It adds
  engines, not machines: for those the cluster needs a node autoscaler, such as Karpenter or EKS Auto Mode.
- **Off, but ready.** `kubectl -n ray-farm scale deployment ray-engine --replicas=0` stops every
  engine, and the autoscaler leaves it at none. `--replicas=1` starts the farm again.
- **Size.** Each engine has 4 CPUs and 4 GB (`resources` in `engines.yaml`), and starts a thread for
  each CPU of its limit. Memory must hold the scene, and all the renders an engine has at once. Few
  large engines need less memory than many small ones, as an engine's threads share one scene.
- **Safety.** Engines run as an ordinary user with no rights, a read-only file system and no access to
  the cluster. The network policy lets only renders in the namespace reach them.

## On Amazon ECS

Put the image in a registry the account can pull from, such as ECR, and the key in Secrets Manager.
Then, with your own VPC, subnets, image and the ARN the first command prints:

```sh
aws secretsmanager create-secret --name ray-farm-key --secret-string "$(cat farm.key)"
aws cloudformation deploy --stack-name ray-farm --template-file packaging/container/aws/ray-farm.yaml \
    --capabilities CAPABILITY_IAM --parameter-overrides Image=<image> FarmKeySecret=<arn> \
    Vpc=<vpc> Subnets=<subnet>,<subnet>
aws cloudformation describe-stacks --stack-name ray-farm --query 'Stacks[0].Outputs'
```

A render is a task that takes a scene from the stack's bucket and leaves the picture there. `Cluster`,
`Bucket`, `RenderTask` and `RenderNetwork` are the stack's outputs:

```sh
raythrower scenes/torture_test.ray --save scene.ray
aws s3 cp scene.ray s3://<Bucket>/scene.ray
aws ecs run-task --cluster <Cluster> --task-definition <RenderTask> --launch-type FARGATE \
    --network-configuration '<RenderNetwork>' --overrides '{"containerOverrides": [
        {"name": "fetch",  "environment": [{"name": "SCENE",   "value": "scene.ray"}]},
        {"name": "render", "environment": [{"name": "OPTIONS", "value": "--aa stratified:grid=4"}]},
        {"name": "store",  "environment": [{"name": "IMAGE",   "value": "image.png"}]}]}'
```

- **Scaling** follows the engines' CPU, between `MinEngines` (1) and `MaxEngines` (8). ECS measures by
  the minute, so it takes a few minutes to grow and about 15 to shrink.
- **Cost.** An engine costs money while it runs, busy or not, so set `MinEngines=0 MaxEngines=0` when the
  farm isn't needed, or delete the stack (its bucket stays). Engines run on Fargate Spot, which costs
  less but which AWS can take back; `CapacityProvider=FARGATE` doesn't.
- **Not tried on AWS yet.** The template passes AWS's checker (`cfn-lint`), and no more is known of it.
  The rest was: the image and compose file on Docker, and the Kubernetes files on k3s 1.31,
  where one engine became four during a render and one again after it.

With EKS, use the Kubernetes files above instead.
