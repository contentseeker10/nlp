# nlp

Natural language processing system for solving Ukrainian school-level planimetry problems about a rhombus.

## Overview

The application accepts raw Ukrainian problem statements (from a spreadsheet bank or command line), normalizes text and geometric notation, performs morphological and dependency analysis via UDPipe 2.12, extracts given quantities and query targets from Universal Dependencies trees, and computes the answer using a taxonomic planimetry ontology with forward chaining.

## Tools used

- C++23
- Python 3.11
- CMake
- Conan 2
- UDPipe 2.12
- pybind11
- uni-algo
- OpenXLSX
- GoogleTest

## Project structure

```text
nlp/
├── core/                  # Embedded Python manager and spreadsheet utilities
├── modules/
│   ├── preprocessor/      # Unicode, unit, token, and homoglyph normalization
│   ├── analyzer/          # UDPipe adapter, CoNLL-U parser, and query target analyzer
│   ├── extractor/         # Dependency-tree fact and relation extraction
│   └── solver/            # Planimetry taxonomy ontology and forward-chaining solver
├── python/                # UDPipe 2.12 bridge with local cache and offline fallback
├── data/                  # Excel problem bank and cached CoNLL-U outputs
├── tests/                 # GoogleTest unit and integration test suite
└── main/                  # CLI entry point
```

## Setup and build

1. Create a Python 3.11 virtual environment and install Python dependencies:

```powershell
python -m venv .venv
.\.venv\Scripts\python.exe -m pip install requests truststore certifi ufal.udpipe
```

2. (Optional, for offline inference without LINDAT API or cache) Place a Ukrainian `.udpipe` model into `models/ukrainian-iu-ud-2.5-191206.udpipe`.

3. Install C++ dependencies with Conan 2 and build with CMake:

```powershell
conan install . --output-folder=build --build=missing -s build_type=Release
cmake -S . -B build/build -DCMAKE_TOOLCHAIN_FILE=build/build/generators/conan_toolchain.cmake
cmake --build build/build --config Release
```

## Usage

Run evaluation on the default problem bank (`data/rhombus_problems.xlsx`):

```powershell
.\build\build\Release\nlp.exe
```

Run evaluation on a custom Excel file:

```powershell
.\build\build\Release\nlp.exe path\to\problems.xlsx
```

Regenerate the default 16-problem rhombus bank:

```powershell
.\build\build\Release\nlp.exe --generate-bank
```

Solve a single problem from the command line (add `--verbose` to print normalized text and derivation steps):

```powershell
.\build\build\Release\nlp.exe --solve "Периметр ромба дорівнює 36 см. Знайдіть сторону ромба." --verbose
```

## Testing

Run the test suite directly or through CTest:

```powershell
.\build\build\Release\nlp_tests.exe
ctest --test-dir build/build -C Release --output-on-failure
```
