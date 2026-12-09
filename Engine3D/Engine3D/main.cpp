#include <iostream>
#include "SceneManager.h"

bool g_VSyncEnabled = false;

int main() {
    int choice = -1;

    while (choice != 0) {
        std::cout << "\n";
        std::cout << "\n=== ENGINE 3D - SCENE MANAGER ===\n";
        std::cout << "\n=== Milestone 1 ===\n";
        std::cout << "1. Blank Window & Camera Debug\n";
        std::cout << "2. Traditional Cube Mesh\n";
        std::cout << "3. Simple Pyramid (.obj)\n";
        std::cout << "4. Complex Car Koenigsegg (.obj)\n";
        std::cout << "5. Boxman Character (.x)\n";
        std::cout << "6. House Environment (.3ds)\n";
        std::cout << "7. Sword Prop (.ms3d)\n";
		std::cout << "\n=== Milestone 2 ===\n";
		std::cout << "8. Textured Cube Lit (.jpg Texture)\n";
		std::cout << "9. Complex Car Koenigsegg (.obj) Lit with Base Colors\n";
		std::cout << "10. Veneno Car (.obj + .mtl) Lit with .png + .jpeg Textures & Base Colors\n";
		std::cout << "11. Hierarchical Scene Graph Demo\n";
		std::cout << "12. Octree Frustum Culling Demo\n";
		std::cout << "13. XML Scene Loader Demo (scenes/demo_scene.xml)\n";
		std::cout << "14. 2D GUI System & Interactive Scene Inspector\n";
        std::cout << "0. Exit Engine\n";
        std::cout << "\nSelect a scene to run: ";

        std::cin >> choice;

        switch (choice) {
        case 1: RunSceneBlank(); break;
        case 2: RunSceneCube(); break;
        case 3: RunSceneModelPyramidOBJ(); break;
        case 4: RunSceneModelComplexOBJ(); break;
        case 5: RunSceneModelX(); break;
        case 6: RunSceneModel3DS(); break;
        case 7: RunSceneModelMS3D(); break;
        case 8: RunSceneCubeTextured(); break;
        case 9: RunSceneModelComplexOBJLit(); break;
		case 10: RunSceneModelVenenoHybridMTL(); break;
		case 11: RunSceneHierarchy(); break;
		case 12: RunSceneOctreeCulling(); break;
		case 13: RunSceneXML(); break;
		case 14: RunSceneGUI(); break;
        case 0: std::cout << "Exiting...\n"; break;
        default: std::cout << "Invalid choice! Try again.\n"; break;
        }
    }

    return 0;
}