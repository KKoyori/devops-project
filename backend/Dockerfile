# --- Compilation ---
FROM debian:trixie-slim AS build
RUN apt-get update \
    && apt-get install -y --no-install-recommends \
        cmake \
        doctest-dev \
        g++ \
        libcpp-httplib-dev \
        libpqxx-dev \
        ninja-build \
        nlohmann-json3-dev \
        pkg-config \
        prometheus-cpp-dev \
    && rm -rf /var/lib/apt/lists/*
WORKDIR /src
COPY . .
RUN cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
    && cmake --build build

# --- Tests : docker build --target test . ---
FROM build AS test
RUN ctest --test-dir build --output-on-failure

# --- Image finale ---
FROM debian:trixie-slim AS runtime
RUN apt-get update \
    && apt-get install -y --no-install-recommends \
        ca-certificates \
        libcpp-httplib0.18 \
        libpqxx-7.10 \
        libprometheus-cpp-core1.0 \
    && rm -rf /var/lib/apt/lists/*
COPY --from=build /src/build/wikimaster /usr/local/bin/wikimaster
USER 10001:10001
EXPOSE 8080 9090
ENTRYPOINT ["/usr/local/bin/wikimaster"]
