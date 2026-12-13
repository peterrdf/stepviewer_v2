/**
 * Chestnut Oak Tree Generator - Header File
 *
 * This header defines the interface for generating 3D Chestnut Oak tree models
 * using the RDF Geometry Kernel SDK C++ API.
 */

#ifndef CHESTNUT_OAK_TREE_H
#define CHESTNUT_OAK_TREE_H

#include <string>
#include <cmath>

// C++ API includes
#include "geom.h"

/**
 * Structure to hold tree generation parameters
 */
struct TreeParameters {
    double width;      // Width of tree base (meters)
    double height;     // Height of tree (meters)
    double depth;      // Depth/length of tree (meters)
    double positionX;  // X coordinate (meters)
    double positionY;  // Y coordinate (meters)
    double positionZ;  // Z coordinate (meters, ground level)
    int branchCount;   // Number of main branches
    int foliageCount;  // Number of foliage clusters
};

/**
 * Generates a Chestnut Oak tree model using C++ API
 *
 * The algorithm creates:
 * - A main trunk (cylinder)
 * - Multiple branches (smaller cylinders)
 * - Foliage canopy (cones representing foliage clusters)
 *
 * @param params Tree generation parameters
 * @return OwlModel handle to the created model, or 0 on failure
 */
OwlModel GenerateChestnutOakTree(const TreeParameters& params);

/**
 * Saves the model to an RDF file
 *
 * @param model Model handle returned by GenerateChestnutOakTree()
 * @param filePath Output file path (e.g., "tree.rdf")
 * @return 0 on success, -1 on failure
 */
int SaveModel(OwlModel model, const char* filePath);

#endif // CHESTNUT_OAK_TREE_H