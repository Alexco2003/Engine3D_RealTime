#pragma once

// Global engine setting: false = V-Sync OFF (uncapped FPS), true = V-Sync ON
extern bool g_VSyncEnabled;

// Function declarations for different scene runs
int RunSceneBlank();
int RunSceneCube();
int RunSceneModelPyramidOBJ();
int RunSceneModelComplexOBJ();
int RunSceneModelX();
int RunSceneModel3DS();
int RunSceneModelMS3D();
int RunSceneCubeTextured();
int RunSceneModelComplexOBJLit();
int RunSceneModelVenenoHybridMTL();
int RunSceneHierarchy();
int RunSceneOctreeCulling();
int RunSceneXML();
int RunSceneGUI();