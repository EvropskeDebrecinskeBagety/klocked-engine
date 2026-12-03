mkdir -p build
cd build
mkdir -p KlockedEG
mkdir -p resources
cd ..
gcc -O2 -Wall -Wextra -Iinclude -c src/glad.c -o build/KlockedEG/opengl.dll
g++ -std=c++20 -O2 -Wall -Wextra -Iinclude src/main.cpp src/intro.cpp src/pause_menu.cpp src/console.cpp build/KlockedEG/opengl.dll -o build/klocked -lglfw -ldl -pthread
./build/klocked
