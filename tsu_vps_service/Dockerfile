FROM drogonframework/drogon:latest

RUN apt-get update \
 && apt-get install -y --no-install-recommends libspdlog-dev git \
 && rm -rf /var/lib/apt/lists/*

RUN git clone --depth 1 -b v1.2.4 https://github.com/jupp0r/prometheus-cpp /tmp/prometheus-cpp \
 && cmake -S /tmp/prometheus-cpp -B /tmp/prometheus-cpp/build \
      -DCMAKE_BUILD_TYPE=Release \
      -DENABLE_PUSH=OFF -DENABLE_PULL=OFF \
      -DENABLE_COMPRESSION=OFF -DENABLE_TESTING=OFF \
      -DBUILD_SHARED_LIBS=OFF \
      -DCMAKE_POSITION_INDEPENDENT_CODE=ON \
 && cmake --build /tmp/prometheus-cpp/build -j"$(nproc)" \
 && cmake --install /tmp/prometheus-cpp/build \
 && rm -rf /tmp/prometheus-cpp

WORKDIR /src
COPY . ./tsu_vps_service

RUN cmake -S tsu_vps_service -B build -DCMAKE_BUILD_TYPE=Release \
 && cmake --build build -j"$(nproc)"

EXPOSE 8080
CMD ["/src/build/core/core_app/core_app"]