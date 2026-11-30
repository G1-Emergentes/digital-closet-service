FROM drogonframework/drogon:latest

RUN apt-get update && apt-get install -y --no-install-recommends ca-certificates && rm -rf /var/lib/apt/lists/*

WORKDIR /app
COPY . .
# The empty toolchain overrides the Windows vcpkg path set in CMakeLists.txt.
RUN cmake -S . -B out -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE= -DBUILD_TESTING=OFF \
    && cmake --build out --parallel 2 \
    && mkdir uploads && chown nobody uploads

USER nobody
# The service listens on 8081; on Render set PORT=8081.
EXPOSE 8081
CMD ["./out/digital-closet-service"]
