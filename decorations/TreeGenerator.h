// TreeGenerator.h
// Generates a fractal 3D tree using RDF Ltd Geometry Kernel SDK.
// Cross‑platform C++ class.

#pragma once

#include "engine.h"
#include <random>
#include <cmath>

#define _USE_MATH_DEFINES
#include <math.h>


class TreeGenerator {
public:
    // Constructor creates a new RDF model.
    TreeGenerator();
    ~TreeGenerator();

    // Generates a tree.
    // w: trunk radius (width), h: trunk length (height), d: unused depth parameter.
    // x,y,z: base location of the trunk.
    // outputPath: file path to save the generated model.
    bool generate(double w, double h, double d,
                  double x, double y, double z,
                  const char* outputPath);

private:
    // Recursive helper to add a branch (and its sub‑branches).
    void addBranch(double length, double radius,
                   double posX, double posY, double posZ,
                   int depth);

    // Utility to create a cylinder instance.
    int64_t createCylinder(double length, double radius, int segmentation = 16);

    // Utility to create a transformation instance.
    int64_t createTransformation(const double* matrix12);

    // Compute a 12‑element transformation matrix (row‑major 3×4).
    void computeMatrix(double yaw, double pitch,
                       double tx, double ty, double tz,
                       double* outMatrix12);

    // RDF handles.
    int64_t model_ = 0;
    int64_t rootCollection_ = 0;
    int64_t classCylinder_ = 0;
    int64_t classTransformation_ = 0;
    int64_t classCollection_ = 0;
    int64_t classMatrix_ = 0;
    int64_t propertyLength_ = 0;
    int64_t propertyRadius_ = 0;
    int64_t propertySegmentation_ = 0;    
    int64_t propertyMatrix_ = 0;
    int64_t propertyObject_ = 0;
    int64_t propertyObjects_ = 0;
    std::mt19937 rng_;
    std::uniform_real_distribution<double> angleDist_; // for yaw/pitch
    const double minLength_ = 0.1; // stop recursion when branch is too short
    const double lengthFactor_ = 0.7; // scale for child length
    const double radiusFactor_ = 0.6; // scale for child radius
    const int maxDepth_ = 8; // safety limit
};
