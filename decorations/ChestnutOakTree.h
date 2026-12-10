// _rdf_mvc.cpp: Chestnut Oak tree 3D model generator
// Generates a parametric Chestnut Oak tree model using RDF Ltd Geometry Kernel SDK
//
// Input parameters:
//   w - tree width (crown diameter) in metres
//   h - tree height in metres
//   d - tree depth (crown depth) in metres
//   X, Y, Z - location coordinates in metres

#include "engine.h"
#include "geom.h"
#include <vector>
#include <cmath>

using namespace std;
using namespace GEOM;

// Constants for tree geometry
const double TREE_BRANCHES_LEVELS = 5;
const double TREE_BRANCHES_PER_LEVEL = 6;
const double TREE_TRUNK_TAPER = 0.7;  // Trunk narrows from bottom to top
const double TREE_CROWN_SHAPE = 0.6;  // Crown shape factor (0.5 = spherical, <0.5 = conical)

// Chestnut Oak specific properties
const double CHESTNUT_OAK_BRANCH_ANGLE = 45.0;  // Branches angle from trunk (degrees)
const double CHESTNUT_OAK_CROWN_DENSITY = 0.8;  // Foliage density factor

// ************************************************************************************************
// Create a trunk cylinder with proper dimensions
// ************************************************************************************************
Cylinder CreateTrunk(int64_t model, double height, double baseRadius)
{
    // Trunk height is a fraction of total tree height
    double trunkHeight = height * 0.25;  // Trunk is 25% of total height
    if (trunkHeight < 1.0) trunkHeight = 1.0;  // Minimum trunk height

    // Base radius based on tree width
    double trunkRadius = baseRadius * 0.15;  // Trunk is 15% of tree width
    if (trunkRadius < 0.1) trunkRadius = 0.1;  // Minimum trunk radius

    auto cylinder = Cylinder::Create(model, "Trunk");
    cylinder.set_radius(trunkRadius);
    cylinder.set_length(trunkHeight);
    cylinder.set_segmentationParts(32);  // Smooth cylinder

    return cylinder;
}

// ************************************************************************************************
// Create a foliage sphere cluster for the tree crown
// ************************************************************************************************
vector<Sphere> CreateFoliageCluster(int64_t model, double crownRadius, int count)
{
    vector<Sphere> foliageParts;

    // Adjust radius based on tree dimensions
    double foliageRadius = crownRadius * 0.3;  // Each foliage sphere is 30% of crown radius
    if (foliageRadius < 0.5) foliageRadius = 0.5;  // Minimum foliage sphere size

    for (int i = 0; i < count; i++) {
        // Random-ish distribution using golden spiral pattern
        double theta = i * 2.399963229728653;  // Golden angle in radians
        double cosTheta = cos(theta);
        double sinTheta = sin(theta);

        // Distribute spheres in a roughly spherical cluster
        double radiusOffset = (i / (double)count) * crownRadius * 0.8;
        double x = cosTheta * radiusOffset;
        double y = sinTheta * radiusOffset;
        double z = (i / (double)count - 0.5) * crownRadius * 0.8;

        auto sphere = Sphere::Create(model, "Foliage");
        sphere.set_radius(foliageRadius);
        sphere.set_segmentationParts(16);  // Reasonable sphere detail

        // Create transformation for positioning
        auto transformation = Transformation::Create(model);
        auto matrix = Matrix::Create(model);

        // Position sphere relative to crown center
        matrix.set__41(x);
        matrix.set__42(y);
        matrix.set__43(z);

        // Scale slightly for natural variation
        matrix.set__11(1.0 + (rand() % 20 - 10) * 0.01);  // +/- 10% scale variation
        matrix.set__22(1.0 + (rand() % 20 - 10) * 0.01);
        matrix.set__33(1.0 + (rand() % 20 - 10) * 0.01);

        transformation.set_matrix(matrix);
        transformation.set_object(sphere);

        foliageParts.push_back(sphere);
    }

    return foliageParts;
}

// ************************************************************************************************
// Create a branch cone/cylinder
// ************************************************************************************************
Cone CreateBranch(int64_t model, double length, double baseRadius, int segments)
{
    auto branch = Cone::Create(model, "Branch");
    branch.set_radius(baseRadius);
    branch.set_height(length);
    branch.set_segmentationParts(segments);

    return branch;
}

// ************************************************************************************************
// Create branches radiating from trunk
// ************************************************************************************************
vector<Cone> CreateBranches(int64_t model, double trunkHeight, double trunkRadius, double crownWidth, double crownDepth)
{
    vector<Cone> branches;
    int levels = (int)TREE_BRANCHES_LEVELS;
    int branchesPerLevel = (int)TREE_BRANCHES_PER_LEVEL;

    for (int level = 0; level < levels; level++) {
        // Height along trunk (starting from bottom)
        double levelHeight = trunkHeight * (0.2 + (level / (double)levels) * 0.7);
        double currentRadius = trunkRadius * (TREE_TRUNK_TAPER + (1 - TREE_TRUNK_TAPER) * (level / (double)levels));

        // Branch length decreases with height
        double branchLength = (crownWidth + crownDepth) * 0.2 * (1.0 - level / (double)levels);
        if (branchLength < 0.5) branchLength = 0.5;

        for (int b = 0; b < branchesPerLevel; b++) {
            // Calculate branch angle (increases with height)
            double angleFromTrunk = CHESTNUT_OAK_BRANCH_ANGLE * (0.5 + level / (double)levels);
            double angleRad = angleFromTrunk * 3.14159265359 / 180.0;

            // Azimuth angle around trunk
            double azimuth = b * 360.0 / branchesPerLevel * 3.14159265359 / 180.0;

            // Calculate branch end position
            double branchX = currentRadius + branchLength * sin(angleRad) * cos(azimuth);
            double branchY = currentRadius + branchLength * sin(angleRad) * sin(azimuth);
            double branchZ = levelHeight + branchLength * cos(angleRad);

            // Create branch cone
            auto branch = Cone::Create(model, "Branch");
            branch.set_radius(currentRadius * 0.6);
            branch.set_height(branchLength);
            branch.set_segmentationParts(12);

            // Create transformation for branch
            auto transformation = Transformation::Create(model);
            auto matrix = Matrix::Create(model);

            // Position branch
            matrix.set__41(branchX);
            matrix.set__42(branchY);
            matrix.set__43(branchZ);

            // Orient branch (rotate to point outward)
            double cosAz = cos(azimuth);
            double sinAz = sin(azimuth);
            double cosAng = cos(angleRad);
            double sinAng = sin(angleRad);

            // Set orientation matrix
            matrix.set__11(cosAz * cosAng);
            matrix.set__21(sinAz * cosAng);
            matrix.set__31(-sinAng);

            matrix.set__12(-sinAz);
            matrix.set__22(cosAz);
            matrix.set__32(0);

            matrix.set__13(cosAz * sinAng);
            matrix.set__23(sinAz * sinAng);
            matrix.set__33(cosAng);

            //matrix.set__14(0);
            //matrix.set__24(0);
            //matrix.set__34(1);

            transformation.set_matrix(matrix);
            transformation.set_object(branch);

            branches.push_back(branch);
        }
    }

    return branches;
}

// ************************************************************************************************
// Create a material for the tree trunk (brown bark)
// ************************************************************************************************
Material CreateTrunkMaterial(int64_t model)
{
    // Brown bark color
    auto ambient = ColorComponent::Create(model);
    ambient.set_R(0.2);
    ambient.set_G(0.1);
    ambient.set_B(0.05);
    ambient.set_W(1.0);

    auto diffuse = ColorComponent::Create(model);
    diffuse.set_R(0.4);
    diffuse.set_G(0.25);
    diffuse.set_B(0.15);
    diffuse.set_W(1.0);

    auto specular = ColorComponent::Create(model);
    specular.set_R(0.1);
    specular.set_G(0.1);
    specular.set_B(0.1);
    specular.set_W(0.3);

    auto color = Color::Create(model);
    color.set_ambient(ambient);
    color.set_diffuse(diffuse);
    color.set_specular(specular);

    auto material = Material::Create(model, "TrunkMaterial");
    material.set_color(color);

    return material;
}

// ************************************************************************************************
// Create a material for the foliage (green leaves)
// ************************************************************************************************
Material CreateFoliageMaterial(int64_t model)
{
    // Chestnut Oak green leaves
    auto ambient = ColorComponent::Create(model);
    ambient.set_R(0.1);
    ambient.set_G(0.25);
    ambient.set_B(0.1);
    ambient.set_W(1.0);

    auto diffuse = ColorComponent::Create(model);
    diffuse.set_R(0.25);
    diffuse.set_G(0.5);
    diffuse.set_B(0.25);
    diffuse.set_W(1.0);

    auto specular = ColorComponent::Create(model);
    specular.set_R(0.05);
    specular.set_G(0.1);
    specular.set_B(0.05);
    specular.set_W(0.2);

    auto color = Color::Create(model);
    color.set_ambient(ambient);
    color.set_diffuse(diffuse);
    color.set_specular(specular);

    auto material = Material::Create(model, "FoliageMaterial");
    material.set_color(color);

    return material;
}

// ************************************************************************************************
// Create a Chestnut Oak tree model
//
// Parameters:
//   w     - tree width (crown diameter) in metres
//   h     - tree height in metres
//   d     - tree depth (crown depth) in metres
//   X, Y, Z - location coordinates in metres
//
// Returns: OwlModel handle (0 on failure)
// ************************************************************************************************
int64_t CreateChestnutOakTree(double w, double h, double d, double X, double Y, double Z)
{
    // Validate inputs
    if (w <= 0 || h <= 0 || d <= 0) {
        return 0;
    }

    // Create model
    int64_t model = CreateModel();
    if (model == 0) {
        return 0;
    }

    // Calculate derived dimensions
    double crownRadius = w * 0.5;    // Crown radius from width
    double crownDepthRadius = d * 0.5; // Crown depth radius
    double trunkHeight = h * 0.25;   // Trunk is 25% of total height
    double trunkRadius = w * 0.075;  // Trunk radius from width

    // Clamp values
    if (trunkHeight < 1.0) trunkHeight = 1.0;
    if (trunkRadius < 0.1) trunkRadius = 0.1;
    if (crownRadius < 0.5) crownRadius = 0.5;
    if (crownDepthRadius < 0.5) crownDepthRadius = 0.5;

    // Create materials
    auto trunkMaterial = CreateTrunkMaterial(model);
    auto foliageMaterial = CreateFoliageMaterial(model);

    // Create trunk
    auto trunk = CreateTrunk(model, h, w * 0.5);
    trunk.set_material(trunkMaterial);

    // Apply trunk transformation (position at base)
    auto trunkTransformation = Transformation::Create(model);
    auto trunkMatrix = Matrix::Create(model);
    trunkMatrix.set__41(X);
    trunkMatrix.set__42(Y);
    trunkMatrix.set__43(Z);
    trunkTransformation.set_matrix(trunkMatrix);
    trunkTransformation.set_object(trunk);

    // Create branches
    auto branches = CreateBranches(model, trunkHeight, trunkRadius, w, d);
    for (auto& branch : branches) {
        branch.set_material(trunkMaterial);
    }

    // Create foliage cluster
    // Adjust crown shape based on aspect ratio
    double avgCrownRadius = (crownRadius + crownDepthRadius) * 0.5;
    int foliageCount = (int)(avgCrownRadius * avgCrownRadius * 2);  // Density based on crown area

    auto foliage = CreateFoliageCluster(model, avgCrownRadius, foliageCount);
    for (auto& sphere : foliage) {
        sphere.set_material(foliageMaterial);
    }

    // Create a collection for the entire tree
    auto treeCollection = Collection::Create(model, "ChestnutOakTree");
    vector<Solid> treeParts;

    // Add trunk
    treeParts.push_back(trunk);

    // Add branches
    for (auto& branch : branches) {
        treeParts.push_back(branch);
    }

    // Add foliage spheres
    for (auto& sphere : foliage) {
        treeParts.push_back(sphere);
    }

    treeCollection.set_objects(&treeParts[0], (int64_t)treeParts.size());

    // Create tree transformation (position at location)
    auto treeTransformation = Transformation::Create(model, "TreeTransformation");
    auto treeMatrix = Matrix::Create(model);

    // Position the entire tree at location (X, Y, Z)
    // The trunk is already positioned, but we need to adjust for the collection origin
    treeMatrix.set__41(X);
    treeMatrix.set__42(Y);
    treeMatrix.set__43(Z + trunkHeight * 0.5);  // Center of trunk

    treeTransformation.set_matrix(treeMatrix);
    treeTransformation.set_object(treeCollection);

    return model;
}

// ************************************************************************************************
// Create a Chestnut Oak tree with simplified API
// This is a convenience function for programmatic use
// ************************************************************************************************
int64_t CreateTree(double w, double h, double d, double X, double Y, double Z)
{
    return CreateChestnutOakTree(w, h, d, X, Y, Z);
}
