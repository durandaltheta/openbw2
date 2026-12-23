# Build
To build the wasm web player:
```
cmake -Bbuild -GNinja
cmake --build build --parallel openbw-web
```

To build standalone local-only sandbox
```
cmake -Bbuild -GNinja
cmake --build build --parallel openbw-sandbox 
```

# OpenBW

Instructions for building and using OpenBW (with BWAPI) is at https://github.com/OpenBW/bwapi.
