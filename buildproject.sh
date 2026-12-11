rm -rf build/*
mkdir -p build
gcc -O2 -Wall -Wextra -Iinclude -c src/glad.c -o keg/opengl.dll
gcc -O2 -Wall -Wextra -Iinclude -c src/vulkan.c -o keg/vulkan.dll
g++ -std=c++20 -O2 -Wall -Wextra -Iinclude src/main.cpp src/intro.cpp src/pause_menu.cpp src/console.cpp keg/opengl.dll keg/vulkan.dll -o build/klocked -lglfw -ldl -pthread
cp -r resources build/resources
cp -r keg build/keg
./build/klocked -debug
