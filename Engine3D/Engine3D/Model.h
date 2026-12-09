#ifndef MODEL_H
#define MODEL_H

#include <glad/glad.h>
#include <glm/glm.hpp>

// Assimp libraries for loading 3D files
#include <assimp/Importer.hpp>
#include <assimp/scene.h>
#include <assimp/postprocess.h>

#include "Mesh.h"
#include "Shader.h"

#include <string>
#include <vector>
#include <iostream>

#include "stb_image.h"

class Model {
public:
    // A model can be made of multiple meshes (e.g. a car has a mesh for the body, and meshes for the wheels)
    std::vector<Mesh> meshes;
    std::string directory;
    std::vector<Texture> textures_loaded; // Stores all textures loaded so far to avoid duplicates
    std::vector<std::string> textures_failed; // Avoids retrying missing texture paths
    bool loadTexturesEnabled = true;

    // Constructor: give it a file path (like "house.obj") and it loads it
    // Pass loadTextures = false for untextured / flat-shaded models to skip external image lookups
    Model(std::string const& path, bool loadTextures = true)
        : loadTexturesEnabled(loadTextures) {
        loadModel(path);
    }

    // Draws all the meshes that make up this model
    void Draw(Shader& shader, bool ignoreMeshMaterial = false) {
        for (unsigned int i = 0; i < meshes.size(); i++)
            meshes[i].Draw(shader, ignoreMeshMaterial);
    }

private:
    // Uses Assimp to read the file
    void loadModel(std::string const& path) {
        Assimp::Importer importer;

        // Read the file: triangulate polygons, flip UVs, and generate normals if missing
        const aiScene* scene = importer.ReadFile(path, aiProcess_Triangulate | aiProcess_FlipUVs | aiProcess_GenNormals);

        // Check if something went wrong (file not found, corrupted, etc.)
        if (!scene || scene->mFlags & AI_SCENE_FLAGS_INCOMPLETE || !scene->mRootNode) {
            std::cout << "ERROR::ASSIMP:: " << importer.GetErrorString() << std::endl;
            return;
        }

        // Save the folder path where the model is located
        directory = path.substr(0, path.find_last_of('/'));

        // Start processing the data from the root node
        processNode(scene->mRootNode, scene);
    }

    // Goes through the model's hierarchy and processes each mesh it finds
    void processNode(aiNode* node, const aiScene* scene) {
        // Process all meshes in the current node
        for (unsigned int i = 0; i < node->mNumMeshes; i++) {
            aiMesh* mesh = scene->mMeshes[node->mMeshes[i]];
            meshes.push_back(processMesh(mesh, scene));
        }
        // Then do the same for all its children nodes
        for (unsigned int i = 0; i < node->mNumChildren; i++) {
            processNode(node->mChildren[i], scene);
        }
    }

    // Translates Assimp's data format into our own custom Mesh data format
    Mesh processMesh(aiMesh* mesh, const aiScene* scene) {
        std::vector<Vertex> vertices;
        std::vector<unsigned int> indices;
        std::vector<Texture> textures;

        // 1. Get all the Vertices (Points in 3D space)
        for (unsigned int i = 0; i < mesh->mNumVertices; i++) {
            Vertex vertex;
            glm::vec3 vector;

            // X, Y, Z coordinates
            vector.x = mesh->mVertices[i].x;
            vector.y = mesh->mVertices[i].y;
            vector.z = mesh->mVertices[i].z;
            vertex.Position = vector;

            // Normals (Which way the point is facing)
            if (mesh->HasNormals()) {
                vector.x = mesh->mNormals[i].x;
                vector.y = mesh->mNormals[i].y;
                vector.z = mesh->mNormals[i].z;
                vertex.Normal = vector;
            }

            // Texture Coordinates (Where the image goes on the point)
            if (mesh->mTextureCoords[0]) {
                glm::vec2 vec;
                vec.x = mesh->mTextureCoords[0][i].x;
                vec.y = mesh->mTextureCoords[0][i].y;
                vertex.TexCoords = vec;
            }
            else {
                vertex.TexCoords = glm::vec2(0.0f, 0.0f);
            }

            vertices.push_back(vertex);
        }

        // 2. Get all the Indices (Connect-the-dots instructions for triangles)
        for (unsigned int i = 0; i < mesh->mNumFaces; i++) {
            aiFace face = mesh->mFaces[i];
            for (unsigned int j = 0; j < face.mNumIndices; j++)
                indices.push_back(face.mIndices[j]);
        }

        // 3. Process material textures (diffuse & specular maps) and .mtl colors
        MeshMaterial meshMat;
        bool hasMat = false;

        if (mesh->mMaterialIndex >= 0) {
            aiMaterial* material = scene->mMaterials[mesh->mMaterialIndex];

            if (loadTexturesEnabled) {
                // Load diffuse maps (base color textures)
                std::vector<Texture> diffuseMaps = loadMaterialTextures(material, aiTextureType_DIFFUSE, "texture_diffuse");
                textures.insert(textures.end(), diffuseMaps.begin(), diffuseMaps.end());

                // Load specular maps (shininess/reflection textures)
                std::vector<Texture> specularMaps = loadMaterialTextures(material, aiTextureType_SPECULAR, "texture_specular");
                textures.insert(textures.end(), specularMaps.begin(), specularMaps.end());
            }

            // Read .mtl material colors (Kd, Ks, Ns)
            aiColor3D color(0.8f, 0.8f, 0.8f);
            if (material->Get(AI_MATKEY_COLOR_DIFFUSE, color) == AI_SUCCESS) {
                meshMat.diffuse = glm::vec3(color.r, color.g, color.b);
                hasMat = true;
            }
            if (material->Get(AI_MATKEY_COLOR_SPECULAR, color) == AI_SUCCESS) {
                meshMat.specular = glm::vec3(color.r, color.g, color.b);
            }
            float shininess = 32.0f;
            if (material->Get(AI_MATKEY_SHININESS, shininess) == AI_SUCCESS && shininess > 0.0f) {
                meshMat.shininess = shininess;
            }
        }

        // Return a new Mesh object built with the data we just extracted
        return Mesh(vertices, indices, textures, meshMat, hasMat);;
    }

    // Checks all material textures of a given type and loads them if they haven't been loaded yet
    std::vector<Texture> loadMaterialTextures(aiMaterial* mat, aiTextureType type, std::string typeName) {
        std::vector<Texture> textures;
        for (unsigned int i = 0; i < mat->GetTextureCount(type); i++) {
            aiString str;
            mat->GetTexture(type, i, &str);

            // Check if this texture was already loaded or previously failed
            bool skip = false;
            for (unsigned int j = 0; j < textures_loaded.size(); j++) {
                if (textures_loaded[j].path == str.C_Str()) {
                    textures.push_back(textures_loaded[j]);
                    skip = true;
                    break;
                }
            }
            if (!skip) {
                for (const auto& failedPath : textures_failed) {
                    if (failedPath == str.C_Str()) {
                        skip = true;
                        break;
                    }
                }
            }

            // If not loaded yet, load it from disk and cache it (skip if file is missing)
            if (!skip) {
                unsigned int texID = TextureFromFile(str.C_Str(), this->directory);
                if (texID != 0) {
                    Texture texture;
                    texture.id = texID;
                    texture.type = typeName;
                    texture.path = str.C_Str();
                    textures.push_back(texture);
                    textures_loaded.push_back(texture);
                }
                else {
                    textures_failed.push_back(str.C_Str());
                }
            }
        }
        return textures;
    }

    // Loads an image file from disk using stb_image and uploads it to OpenGL as a 2D texture
    unsigned int TextureFromFile(const char* path, const std::string& directory) {
        std::string filename = std::string(path);
        filename = directory + '/' + filename;

        unsigned int textureID;
        glGenTextures(1, &textureID);

        int width, height, nrComponents;
        stbi_set_flip_vertically_on_load(false);
        unsigned char* data = stbi_load(filename.c_str(), &width, &height, &nrComponents, 0);
        if (data) {
            // Determine the color format based on the number of channels in the image
            GLenum format = GL_RGB;
            if (nrComponents == 1)
                format = GL_RED;
            else if (nrComponents == 3)
                format = GL_RGB;
            else if (nrComponents == 4)
                format = GL_RGBA;

            // Upload pixel data to the GPU and generate mipmaps (smaller versions for distant rendering)
            glBindTexture(GL_TEXTURE_2D, textureID);
            // Disable byte-alignment restriction so images of any width (even non-multiples of 4) load safely
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            glTexImage2D(GL_TEXTURE_2D, 0, format, width, height, 0, format, GL_UNSIGNED_BYTE, data);
            glGenerateMipmap(GL_TEXTURE_2D);

            // Set texture wrapping (repeat) and filtering (smooth transitions)
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

            // Free the image memory on the CPU now that it lives on the GPU
            stbi_image_free(data);
        }
        else {
            std::cout << "Texture failed to load at path: " << filename << " (falling back to material color)" << std::endl;
            glDeleteTextures(1, &textureID);
            stbi_image_free(data);
            return 0;
        }

        return textureID;
    }
};
#endif