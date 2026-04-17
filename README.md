# xraymcExample2

A minimal example demonstrating how to use the [XRayMClib](https://github.com/medicalphysics/XRayMClib) C++ library to run a Monte Carlo X-ray dose simulation on a tetrahedral mesh geometry.

## What this example demonstrates

The simulation models a diagnostic X-ray tube aimed at a water sphere containing an internal aluminum torus:

- **Geometry** — a tetrahedral mesh with two material regions (collections):
  - Collection 0: liquid water (default) — the outer sphere
  - Collection 1: aluminium at 2.7 g/cm³ — the inner torus
- **Source** — an 80 kV diagnostic X-ray beam (DXBeam) with an 8° anode angle, collimated to ±10° in both directions, positioned 30 cm from the mesh
- **Transport** — 1×10⁸ photon histories (100 exposures × 10⁶ particles) run in parallel across all CPU cores
- **Dose scoring** — mean absorbed dose (mGy, normalised to 1 mGy·cm² DAP) accumulated per tetrahedron
- **Visualisation** — PNG images rendered from six viewing angles showing:
  - The bare geometry with beam lines (`sphereXX.png`)
  - The full mesh coloured by dose (`sphereDoseXX.png`)
  - The aluminum torus alone coloured by dose (`sphereDoseFilteredXX.png`)

## Prerequisites

| Requirement | Minimum version |
|---|---|
| CMake | 3.20 |
| C++ compiler with C++23 support | MSVC ≥ 16.8 or Clang ≥ 13.0 |
| Internet access at configure time | (CMake downloads XRayMClib and the IAEA physics database automatically) |

## Building

```bash
# 1. Clone this repository
git clone https://github.com/medicalphysics/xraymcExample2.git
cd xraymcExample2

# 2. Configure — CMake fetches XRayMClib and the EPICS physics database automatically
cmake -B build -DCMAKE_BUILD_TYPE=Release

# 3. Build
cmake --build build --config Release
```

CMake's `FetchContent` module clones XRayMClib from GitHub at configure time. The two CMake options set in [CMakeLists.txt](CMakeLists.txt) control optional features:

| CMake option | Default in this project | Effect |
|---|---|---|
| `XRAYMCLIB_EPICS_DOWNLOAD` | `ON` | Downloads the IAEA EPICS 2023 cross-section database automatically |
| `XRAYMCLIB_USE_LOADPNG` | `ON` | Enables PNG image output via the bundled lodepng library |

## Running

After a successful build the executable and all required data files are placed in the build output directory:

```bash
# Windows (MSVC)
.\build\Release\xraymcexample2.exe

# Linux / macOS
./build/xraymcexample2
```

The program prints progress to the console and writes the following PNG files to the working directory:

| File pattern | Content |
|---|---|
| `sphere15.png` … `sphere315.png` | World geometry with beam lines, one image per 60° polar step |
| `sphereDose15.png` … `sphereDose315.png` | Full mesh coloured by absorbed dose |
| `sphereDoseFiltered15.png` … `sphereDoseFiltered315.png` | Aluminum torus only, coloured by absorbed dose |

## Mesh data

The tetrahedral mesh files `sphere.node` and `sphere.ele` in the [data/](data/) directory were generated from a surface STL using [TetGen](https://wias-berlin.de/software/index.jsp?id=TetGen):

```bash
tetgen -pAz sphere.stl
```

- `-p` — tetrahedralises the input surface mesh
- `-A` — assigns region attributes (collection indices) used by xraymclib to identify material regions
- `-z` — uses zero-based node indexing

The mesh is scaled by 0.2 at load time to convert from the original coordinate units to the centimetre-based world coordinate system expected by xraymclib.

## Project structure

```
xraymcExample2/
├── CMakeLists.txt   # Build configuration; fetches XRayMClib via FetchContent
├── main.cpp         # Simulation source code with detailed inline comments
├── data/
│   ├── sphere.node  # TetGen vertex file
│   └── sphere.ele   # TetGen element (tetrahedron) file
└── README.md
```

## License

GPL-3.0 — see [LICENSE](LICENSE).
