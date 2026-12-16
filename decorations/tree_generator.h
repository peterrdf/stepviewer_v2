#ifndef TREE_GENERATOR_H
#define TREE_GENERATOR_H

#include <string>

// Forward declarations for RDF Geometry Kernel types
//typedef unsigned int OwlModel;
//typedef unsigned int OwlClass;
//typedef unsigned int OwlInstance;

/**
 * @brief Tree3DGenerator - Generate a 3D tree model using RDF Geometry Kernel SDK
 *
 * This class provides functionality to generate tree 3D models with configurable
 * dimensions (width, height, depth) and placement coordinates (X, Y, Z).
 *
 * The generator creates:
 * - A main trunk composed of multiple segments
 * - Branches at various heights with rotational distribution
 * - Foliage/leaves at the top of the tree
 */
class Tree3DGenerator {
public:
    /**
     * @brief Construct a new Tree3DGenerator object
     *
     * @param width Tree width (meters)
     * @param height Tree height (meters)
     * @param depth Tree depth (meters)
     * @param x X coordinate position (meters)
     * @param y Y coordinate position (meters)
     * @param z Z coordinate position (meters)
     */
    Tree3DGenerator(double width, double height, double depth,
                    double x = 0.0, double y = 0.0, double z = 0.0);

    /**
     * @brief Generate the tree model
     * @return true if successful
     * @return false if an error occurred
     */
    bool generateTree();

    /**
     * @brief Save the generated model to a file
     *
     * @param filename Output filename (e.g., "tree_model.rnd")
     * @return true if successful
     * @return false if an error occurred
     */
    bool saveModel(const char* filename);

private:
    /**
     * @brief Create the main trunk of the tree
     * @return true if successful
     * @return false if an error occurred
     */
    bool createTrunk();

    /**
     * @brief Create branches at various heights
     * @return true if successful
     * @return false if an error occurred
     */
    bool createBranches();

    /**
     * @brief Create a single branch segment
     *
     * @param parentCollection Parent collection instance
     * @param angleX X-axis rotation angle (degrees)
     * @param angleZ Z-axis rotation angle (degrees)
     * @param height Segment height (meters)
     * @param length Segment length (meters)
     * @param width Segment width (meters)
     * @return true if successful
     * @return false if an error occurred
     */
    bool createBranchSegment(OwlInstance parentCollection,
                           double angleX, double angleZ,
                           double height, double length, double width);

    /**
     * @brief Create foliage at the top of the tree
     * @return true if successful
     * @return false if an error occurred
     */
    bool createLeaves();

    /**
     * @brief Set the position of the entire tree
     * @return true if successful
     * @return false if an error occurred
     */
    bool setPosition();

    // Tree dimensions
    double m_width;
    double m_height;
    double m_depth;

    // Position coordinates
    double m_x;
    double m_y;
    double m_z;

    // RDF model and instances
    OwlModel m_owlModel;
    OwlClass m_pTreeCollectionClass;
    OwlInstance m_pTreeCollection;
};

#endif // TREE_GENERATOR_H