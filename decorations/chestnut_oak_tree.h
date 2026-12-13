#ifndef CHESTNUT_OAK_TREE_H
#define CHESTNUT_OAK_TREE_H

#include "engine.h"

/**
 * @brief Creates a Chestnut Oak tree 3D model using RDF Geometry Kernel SDK
 *
 * This function generates a realistic 3D representation of a Chestnut Oak tree
 * with specified dimensions and location.
 *
 * @param model The RDF Geometry Kernel model to add the tree to
 * @param w Width of the tree (arbitrary units)
 * @param h Height of the tree (arbitrary units)
 * @param d Depth of the tree (arbitrary units)
 * @param x X coordinate for tree placement
 * @param y Y coordinate for tree placement
 * @param z Z coordinate for tree placement
 */
void createChestnutOakTree(OwlModel model, double w, double h, double d, double x, double y, double z);

#endif // CHESTNUT_OAK_TREE_H