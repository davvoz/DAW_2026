# DAW_2026

DAW professionale open source in C++20, in sviluppo a fasi. Licenza GPLv3.

Architettura, decisioni, diagrammi e roadmap: [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

## Build

Richiede CMake >= 3.25, un compilatore C++20 (MSVC, o GCC/Clang su altre piattaforme) e connessione di rete alla prima configurazione (le dipendenze sono scaricate via CMake `FetchContent`).

```
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
ctest --test-dir build
```

Stato: Fase 1 (architettura generale, scheletro compilabile e testato).
