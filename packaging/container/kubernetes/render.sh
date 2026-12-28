#!/bin/sh
# Renders a scene on the cluster's farm, from any machine with kubectl:
#
#     render.sh <scene.ray> <image.png> [raythrower's options]
#
# The master runs in the cluster too, where it can reach the engines, in a pod that lasts as long as
# the render. The scene must be an archive with its files in it (raythrower scene.ray --save
# packed.ray); if raythrower is on this machine, this makes one. RAY_NAMESPACE names the namespace
# (ray-farm) and RAYTHROWER the program.
set -eu
[ $# -ge 2 ] || { sed -n '2,10s/^# \{0,1\}//p' "$0" >&2; exit 2; }
SCENE=$1 IMAGE=$2
shift 2
NAMESPACE=${RAY_NAMESPACE:-ray-farm}
RAYTHROWER=${RAYTHROWER:-raythrower}
POD=ray-render-$(date +%s)-$$
WORK=$(mktemp -d)
k() { kubectl -n "$NAMESPACE" "$@"; }
trap 'rm -rf "$WORK"; k delete pod "$POD" --ignore-not-found --wait=false >/dev/null' EXIT
trap 'exit 130' INT TERM

if command -v "$RAYTHROWER" >/dev/null; then
    "$RAYTHROWER" "$SCENE" --save "$WORK/scene.ray" >/dev/null
    SCENE=$WORK/scene.ray
fi
# The same image as the engines', as a master and its engines must be of one version.
FROM=$(k get deployment ray-engine -o 'jsonpath={.spec.template.spec.containers[0].image}')
PULL=$(k get deployment ray-engine -o 'jsonpath={.spec.template.spec.containers[0].imagePullPolicy}')
k create -f - >/dev/null <<POD_END
apiVersion: v1
kind: Pod
metadata:
  name: $POD
  labels: {app: ray-render}
spec:
  restartPolicy: Never
  activeDeadlineSeconds: ${RAY_RENDER_LIMIT:-86400}
  automountServiceAccountToken: false
  terminationGracePeriodSeconds: 1
  securityContext:
    runAsNonRoot: true
    runAsUser: 10001
    runAsGroup: 10001
    fsGroup: 10001
    seccompProfile: {type: RuntimeDefault}
  containers:
    - name: master
      image: $FROM
      imagePullPolicy: $PULL
      args: [sleep, infinity]
      env:
        - {name: RAY_FARM_KEY, value: /etc/ray/farm.key}
      workingDir: /tmp
      resources:
        requests: {cpu: 500m, memory: 1Gi}
      securityContext:
        allowPrivilegeEscalation: false
        readOnlyRootFilesystem: true
        capabilities: {drop: [ALL]}
      volumeMounts:
        - {name: key, mountPath: /etc/ray, readOnly: true}
        - {name: tmp, mountPath: /tmp}
  volumes:
    - name: key
      secret: {secretName: ray-farm-key, defaultMode: 0440}
    - name: tmp
      emptyDir: {}
POD_END
k wait --for=condition=Ready "pod/$POD" --timeout=300s >/dev/null
k exec -i "$POD" -- sh -c 'cat > /tmp/scene.ray' < "$SCENE"
k exec "$POD" -- sh -c 'echo dns:ray-engines > /tmp/engines
    exec raythrower /tmp/scene.ray --engines /tmp/engines --timeout 300 -o /tmp/image.out --png /tmp/image.png "$@"' render "$@"
k exec "$POD" -- cat /tmp/image.png > "$WORK/image.png"
mv "$WORK/image.png" "$IMAGE"
echo "Wrote $IMAGE"
