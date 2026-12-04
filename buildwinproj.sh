mkdir -p build_win64

x86_64-w64-mingw32-g++ -std=c++17 -O2 \
  -Iinclude -Iwin64/include \
  -c src/main.cpp -o build_win64/main.o

x86_64-w64-mingw32-g++ -std=c++17 -O2 \
  -Iinclude -Iwin64/include \
  -c src/console.cpp -o build_win64/console.o
