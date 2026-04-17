
// Example of a simple use case of the xraymclib library.
//
// Scenario:
//   An X-ray tube (DX beam) is aimed at a tetrahedral mesh geometry consisting of:
//     - An outer water sphere (the default material for all mesh collections)
//     - An inner aluminum torus (collection index 1, overridden below)
//   The Monte Carlo transport engine scores absorbed dose in every tetrahedron.
//   After the simulation, the world and dose distribution are rendered to PNG images
//   from multiple viewing angles.
//
// Mesh preparation (done outside this program using TetGen):
//   tetgen -pAz sphere.stl
//   This produces sphere.node (vertex coordinates) and sphere.ele (tetrahedron connectivity).
//   The "-A" flag makes TetGen assign region/collection indices, which xraymclib uses to
//   distinguish different materials within the same mesh file.

#include "xraymc/xraymc.hpp" // Single umbrella header — pulls in all xraymclib components

#include <iostream>

int main()
{
    // -------------------------------------------------------------------------
    // Type aliases
    // -------------------------------------------------------------------------
    // xraymclib is a template library. The template parameters (left at defaults
    // here) control compile-time precision and scoring options.
    //
    // DXBeam<>          — a diagnostic X-ray (DX) point source with a
    //                     polychromatic spectrum generated from tube voltage,
    //                     anode angle, and filtration.
    // TetrahedalMesh<>  — a geometry item built from an unstructured tetrahedral
    //                     mesh; each tetrahedron can belong to a named "collection"
    //                     (material region).
    // World<TetMesh>    — the simulation world; holds one or more geometry items
    //                     and builds the spatial acceleration structure used by
    //                     the transport engine.
    // Material<>        — describes a material by elemental composition and density;
    //                     used when constructing custom materials programmatically.
    using Beam = xraymc::DXBeam<>;
    using TetMesh = xraymc::TetrahedalMesh<>;
    using World = xraymc::World<TetMesh>;
    using Material = xraymc::Material<>;

    // -------------------------------------------------------------------------
    // 1. Build the simulation world
    // -------------------------------------------------------------------------
    std::cout << "Constructing world...";
    World world;

    // Pre-allocate space for the number of geometry items we will add.
    // This avoids internal reallocations that would invalidate item references.
    world.reserveNumberOfItems(1);

    // -------------------------------------------------------------------------
    // 2. Load the tetrahedral mesh from TetGen output files
    // -------------------------------------------------------------------------
    // TetrahedalMeshReader parses the .node / .ele file pair produced by TetGen.
    // .node — list of vertex positions (x, y, z) in the mesh coordinate system.
    // .ele  — list of tetrahedra, each defined by four vertex indices, plus an
    //         optional region/collection attribute (set by TetGen's -A flag).
    xraymc::TetrahedalMeshReader reader;
    reader.readData("sphere.node", "sphere.ele");

    // The mesh was generated in at full scale; scale by 0.2 to bring
    // it into the centimetre-based world coordinate system used by xraymclib.
    // The argument is a uniform scale factor applied to all vertex coordinates.
    reader.scale(.2);

    // -------------------------------------------------------------------------
    // 3. Assign materials to mesh collections
    // -------------------------------------------------------------------------
    // After loading, every collection (region) defaults to liquid water.
    // Collection index 0 = outer water sphere  → kept as water (no change needed).
    // Collection index 1 = inner aluminum torus → overridden below.
    //
    // A material composition is a map from atomic number Z to mass fraction.
    // Pure aluminium: Z=13, mass fraction = 1.0 (100 %).
    std::map<std::uint8_t, double> mat;
    mat[13] = 1; // Z=13 (aluminium), mass fraction = 1.0

    // Apply the composition to collection index 1 (the torus region).
    // changeMaterialComposition(collectionIndex, compositionMap)
    reader.data().changeMaterialComposition(1, mat);

    // Set the mass density of collection 1 in g/cm³.
    // Aluminium density = 2.7 g/cm³.
    reader.data().collectionDensities[1] = 2.7;

    // Validate the mesh data (checks connectivity, normals, material assignments).
    // Returns false if the mesh is degenerate or inconsistent.
    if (!reader.valid())
        return EXIT_FAILURE;

    // -------------------------------------------------------------------------
    // 4. Add the mesh to the world
    // -------------------------------------------------------------------------
    // addItem<T>(data) constructs a geometry item of type T inside the world and
    // returns a reference to it. The reference remains valid for the lifetime of
    // the world object and is used later to query scored dose.
    auto &item = world.addItem<TetMesh>(reader.data());

    // build() finalises the world: constructs bounding-volume hierarchies and
    // other acceleration structures needed by the transport engine.
    // Must be called after all items have been added and positioned.
    world.build();
    std::cout << "Done\n";

    // -------------------------------------------------------------------------
    // 5. Configure the X-ray beam
    // -------------------------------------------------------------------------
    // DXBeam models a point-source diagnostic X-ray tube with a polychromatic
    // Bremsstrahlung + characteristic-line spectrum (Poludniowski & Evans model).
    std::cout << "Setting up a rectangular collimated beam with 80 kV tube voltage...";
    Beam beam;

    // Source position in world coordinates (cm).
    // The source is placed 30 cm along the +Z axis, aimed toward the origin.
    beam.setPosition({0, 0, 30});

    // Two orthogonal direction cosines that define the beam's local coordinate frame.
    // The beam direction is the cross product of the two vectors:
    //   row direction  = {1, 0, 0}  (+X)
    //   column direction = {0, -1, 0}  (-Y)
    //   beam direction  = row × col = {0, 0, -1}  (toward -Z, i.e., toward the mesh)
    beam.setDirectionCosines({1, 0, 0}, {0, -1, 0});

    // Peak tube voltage in kV. Determines the maximum photon energy in the spectrum.
    beam.setTubeVoltage(80);

    // Anode angle in degrees. Affects the heel effect (not modelled) and spectral shape.
    // Typical diagnostic tubes use 6–17 degrees.
    beam.setTubeAnodeAngleDeg(8);

    // Half-angles of the rectangular collimator in degrees (row, column).
    // The full beam field is 2×10° = 20° in each direction.
    beam.setCollimationHalfAnglesDeg(10, 10);

    // Number of independent exposure jobs (parallel batches).
    // Each exposure is run on a separate thread; results are accumulated afterward.
    beam.setNumberOfExposures(100);

    // Number of primary photon histories simulated per exposure batch.
    // Total histories = exposures × particles = 100 × 1 000 000 = 1×10⁸.
    beam.setNumberOfParticlesPerExposure(1E6);

    // Dose-Area Product (DAP) in mGy·cm² used to normalise the scored dose.
    // Setting DAP=1.0 means reported doses are per 1 mGy·cm² of DAP.
    beam.setDAPvalue(1.0);
    std::cout << "Done\n";

    // -------------------------------------------------------------------------
    // 6. Run the Monte Carlo transport simulation
    // -------------------------------------------------------------------------
    // Transport manages the multi-threaded photon transport loop.
    // It samples source photons from the beam spectrum, tracks each photon through
    // the world geometry (using Compton scatter, photoelectric absorption, and
    // coherent scatter cross sections from the EPICS dataset), and accumulates
    // energy deposition in each tetrahedron.
    std::cout << "Running transport simulation:\n";
    xraymc::Transport transport;

    // Optionally limit the thread count (default: all logical CPU cores).
    // transport.setNumberOfThreads(8);

    // runConsole() runs the simulation and prints a live progress bar to stdout.
    // Use transport.run() for a silent (non-console) version.
    transport.runConsole(world, beam);
    std::cout << "Simulation complete\n";

    // -------------------------------------------------------------------------
    // 7. Query scored dose
    // -------------------------------------------------------------------------
    // After transport, each tetrahedron in the mesh holds a DoseScore object.
    // doseScored(i).dose() returns the mean absorbed dose (mGy) in tetrahedron i.
    // Here we find the global maximum to set the colour scale for visualisation.
    double max_dose = 0;
    for (std::size_t i = 0; i < item.numberOfThetrahedrons(); ++i)
        max_dose = std::max(max_dose, item.doseScored(i).dose());

    // -------------------------------------------------------------------------
    // 8. Visualise the geometry
    // -------------------------------------------------------------------------
    // VisualizeWorld is a built-in ray-cast renderer. It renders the world items
    // as solid-shaded surfaces and can overlay beam geometry and dose colour maps.
    // PNG output requires the library to have been built with the loadPNG CMake option ON.
    xraymc::VisualizeWorld viz(world);

    // Camera distance from the world origin (cm).
    viz.setDistance(300);

    // Azimuthal (horizontal rotation) angle of the camera in degrees.
    viz.setAzimuthalAngleDeg(60);

    // suggestFOV(zoom) auto-computes a field of view that fits all world items
    viz.suggestFOV(1);

    // Allocate an RGBA image buffer at the given pixel resolution (width, height).
    auto buffer = viz.createBuffer(1024, 1024);

    // addLineProp(beam, length, lineWidth) draws wire-frame lines representing
    // the beam source position, central ray, and collimation boundaries.
    // length=40 cm is the drawn length of the beam lines; lineWidth=0.1 cm.
    viz.addLineProp(beam, 40, .1);

    // Render a series of images rotating around the polar axis, one every 60°.
    std::cout << "Generating images of the world: sphereXX.png\n";
    for (int i = 15; i < 360; i = i + 60)
    {
        viz.setPolarAngleDeg(i);     // rotate camera to polar angle i (degrees)
        viz.generate(world, buffer); // ray-cast render into buffer
        auto name = "sphere" + std::to_string(i) + ".png";
        viz.savePNG(name, buffer); // write PNG (requires loadPNG CMake option)
    }

    // -------------------------------------------------------------------------
    // 9. Overlay dose colour map on the geometry
    // -------------------------------------------------------------------------
    // addColorByValueItem() activates dose-colour mapping for the specified item.
    // Each tetrahedron face is tinted according to the dose scored in that element.
    viz.addColorByValueItem(world.getItemPointers()[0]);

    // setColorByValueMinMax(min, max) sets the dose range mapped to the colour scale.
    // Using 2 % of max_dose as the upper limit improves contrast in low-dose regions
    // that make up most of the mesh volume.
    viz.setColorByValueMinMax(0, max_dose * 0.02);

    std::cout << "Generating images of sphere dose: sphereDoseXX.png\n";
    for (int i = 15; i < 360; i = i + 60)
    {
        viz.setPolarAngleDeg(i);
        viz.generate(world, buffer);
        auto name = "sphereDose" + std::to_string(i) + ".png";
        viz.savePNG(name, buffer);
    }

    // -------------------------------------------------------------------------
    // 10. Isolate and render only the aluminum torus (collection index 1)
    // -------------------------------------------------------------------------
    // setDisplayCollectionIndexFilter(index) instructs the renderer to show only
    // tetrahedra belonging to the given collection. This lets us visualise the
    // dose deposited in the inner torus without the surrounding water sphere
    // occluding the view.
    std::cout << "Generating images of the dose to the internal aluminum torus: sphereDoseFilteredXX.png\n";
    item.setDisplayCollectionIndexFilter(1);
    for (int i = 15; i < 360; i = i + 60)
    {
        viz.setPolarAngleDeg(i);
        viz.generate(world, buffer);
        auto name = "sphereDoseFiltered" + std::to_string(i) + ".png";
        viz.savePNG(name, buffer);
    }

    return EXIT_SUCCESS;
}