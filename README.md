# Klocked Engine
A bare bones 3D Game Engine inspired by source engine written in C++ (both were written in)

## How it works
Klocked is a "bare bones" type of engine. it doesnt have an editor, just code and opengl 4.6 .
When you want to make a game, you are basically modifying the engine itself.

## Installation
Install gcc, g++ (or any windows alternative), vscode and C++ debugger extension for vscode.

Clone it using http:
https://github.com/filik19/klocked-engine.git
and you have!

## How to compile final project
### For linux
run this in the root of your project:

mkdir -p build
gcc -O2 -Wall -Wextra -Iinclude -c src/glad.c -o build/glad.o
g++ -std=c++20 -O2 -Wall -Wextra -Iinclude src/main.cpp src/intro.cpp src/pause_menu.cpp build/glad.o -o build/klocked -lglfw -ldl -pthread

and copy folder "resources" from project into folder "build" which also contains the build of the game you just compiled
if you want to ship it to someone, zip the content of folder "build" when compiled and copied resources.