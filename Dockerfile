FROM docker.io/library/debian:13-slim AS toolchain
RUN apt-get update && apt-get install -y --no-install-recommends build-essential cmake python3 libsdl3-dev clang-format && rm -rf /var/lib/apt/lists/*
WORKDIR /opt/mgr
FROM toolchain AS build
COPY . .
RUN cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr/local && cmake --build build --parallel 4 && ctest --test-dir build --output-on-failure && DESTDIR=/stage cmake --install build
FROM docker.io/library/debian:13-slim AS runtime
RUN apt-get update && apt-get install -y --no-install-recommends libsdl3-0 python3 && rm -rf /var/lib/apt/lists/*
COPY --from=build /stage/ /
USER 65534:65534
WORKDIR /tmp
ENTRYPOINT ["mgr"]
