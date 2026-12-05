rm -rf build_win64
mkdir -p build_win64
cp -r resources build_win64/resources
cp -r keg build_win64/keg

x86_64-w64-mingw32-g++ -std=c++17 -O2 \
  -Iinclude -Iwin64/include \
  -c src/main.cpp -o build_win64/keg/win64/mn.o

x86_64-w64-mingw32-g++ -std=c++17 -O2 \
  -Iinclude -Iwin64/include \
  -c src/console.cpp -o build_win64/keg/win64/csl.o
