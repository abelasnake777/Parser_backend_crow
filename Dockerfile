FROM ubuntu:22.04

# Install dependencies + repo support
RUN apt-get update && apt-get install -y \
    software-properties-common lsb-release curl \
    && apt-get clean all

# Add Kitware repo for newer CMake
RUN apt-add-repository -y "deb https://apt.kitware.com/ubuntu/ $(lsb_release -cs) main" && \
    curl -fsSL https://apt.kitware.com/keys/kitware-archive-latest.asc | apt-key add - && \
    apt-get update && apt-get install -y \
        g++ \
        cmake \
        git \
        libssl-dev \
        libasio-dev \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /app
COPY . .

# Build
RUN mkdir -p build && cd build && cmake .. && make

EXPOSE 18080
CMD ["./build/crow_api"]
