# Build
To build standalone local-only sandbox
```
cmake -Bbuild -GNinja
cmake --build build --parallel openbw-native
```

Run locally, pass in a path to the data directory containing the game .mpq files and a path to an `.scx` map file:
```
./build/root/native/openbw-native ../data ../data/maps/\(2\)Showdown.scx 

$ ./build/root/native/openbw-native ../data ../data/maps/\(2\)Showdown.scx
$ ls ../data
BrooDat.mpq  maps  Patch_rt.mpq  StarDat.mpq
```


(WIP) To build the wasm web player:
```
cmake -Bbuild -GNinja
cmake --build build --parallel openbw-web
```

# OpenBW

Instructions for building and using OpenBW (with BWAPI) is at https://github.com/OpenBW/bwapi.
