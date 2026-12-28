# Ray's render engine and command-line renderer, for a farm of containers (README.md here).
#
#     docker build -f packaging/container/Dockerfile -t ray-engine .        # from the repository's root
#
# There is no farm key in it: each engine is given one when it starts.
FROM ubuntu:24.04 AS build
RUN apt-get update && apt-get install -y --no-install-recommends ca-certificates cmake g++ git make \
    && rm -rf /var/lib/apt/lists/*
WORKDIR /src
COPY . .
# (The packages this doesn't make want a changelog.)
RUN touch CHANGELOG.md \
    && cmake -S . -B /build -DCMAKE_BUILD_TYPE=Release -DRAY_BUILD_TESTS=OFF -DRAY_USE_CCACHE=OFF \
    && cmake --build /build --target raythrower rayengine --parallel "$(nproc)" \
    && strip /build/raythrower /build/rayengine

# The same system as it was built on, so that its math library is the same one.
FROM ubuntu:24.04
RUN apt-get update && apt-get install -y --no-install-recommends libstdc++6 && rm -rf /var/lib/apt/lists/* \
    && useradd --uid 10001 --user-group --no-create-home --shell /usr/sbin/nologin ray
COPY --from=build /build/raythrower /build/rayengine /usr/local/bin/
COPY packaging/container/ray-container.sh /usr/local/bin/ray-container
COPY LICENSE NOTICE /usr/share/doc/ray/
USER 10001:10001
EXPOSE 7997/tcp 7998/udp
ENTRYPOINT ["ray-container"]
CMD ["rayengine", "--serve"]
