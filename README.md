# How To Run:

## Tile server:
Go to tile_server directory and enter this command:
```
node multi_server.js ../../Tiles/face0.mbtiles ../../Tiles/face1_mod.mbtiles ../../Tiles/face2.mbtiles ../../Tiles/face3.mbtiles ../../Tiles/face4.mbtiles ../../Tiles/face5.mbtiles
```

## Airplane server:
Go to air_server, build it with cmake with:
```
cmake -B build -G Ninja -DCMAKE_CXX_COMPILER=clang++
cmake --build build
```
And turn it on with:
```
./build/AirServer
```

If you also want route data you need to download this dataset and put it in air_server under a name "standing-data-main"
https://github.com/vradarserver/standing-data/tree/main

## Main visualization:
First download emcmake and input these commands to build it
```
source ~/emsdk/emsdk_env.sh
emcmake cmake -B build
cmake --build build
```
Then you can just open it with:
```
python3 -m http.server 5005 -d build
```
And go to this address on your browser.

