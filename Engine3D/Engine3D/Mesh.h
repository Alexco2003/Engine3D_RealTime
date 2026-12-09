#ifndef MESH_H
#define MESH_H

#include <glad/glad.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "Shader.h" // We need our shader to draw the mesh

#include <string>
#include <vector>

// A structure to hold all data for a single point (vertex) in 3D space
struct Vertex {
    glm::vec3 Position;  // Where is this point? (X, Y, Z)
    glm::vec3 Normal;    // Which way is it facing?
    glm::vec2 TexCoords; // How does an image (texture) map to this point? (U, V)
};

// A structure to hold texture information
struct Texture {
    unsigned int id;   // The ID given by OpenGL when we load the image
    std::string type;  // Is this a regular color texture or something else? (diffuse, specular, etc.)
    std::string path;  // The file path of the image (useful to avoid loading the same image twice)
};

// Holds fallback material colors read from .mtl (Kd, Ks, Ns)
struct MeshMaterial {
    glm::vec3 diffuse = glm::vec3(0.8f, 0.8f, 0.8f);
    glm::vec3 specular = glm::vec3(0.5f, 0.5f, 0.5f);
    float shininess = 32.0f;
};

class Mesh {
public:
    // Mesh data
    std::vector<Vertex>       vertices; // List of all points
    std::vector<unsigned int> indices;  // Connect-the-dots instructions to make triangles
    std::vector<Texture>      textures; // Images applied to the mesh
    unsigned int VAO;                   // The "manager" ID that holds all our buffer settings

    MeshMaterial material;
    bool hasMaterial;

    // Constructor: gets the data and sets up the buffers automatically
    Mesh(std::vector<Vertex> vertices, std::vector<unsigned int> indices, std::vector<Texture> textures,
        MeshMaterial material = MeshMaterial(), bool hasMaterial = false) {
        this->vertices = vertices;
        this->indices = indices;
        this->textures = textures;
        this->material = material;
        this->hasMaterial = hasMaterial;

        // Now that we have the data, configure the graphics card
        setupMesh();
    }

    // Function to draw the mesh on the screen
    // If ignoreMeshMaterial is true, keeps the shader's current material uniforms (e.g. XML color override)
    void Draw(Shader& shader, bool ignoreMeshMaterial = false) {

        unsigned int diffuseNr = 1;
        unsigned int specularNr = 1;

        if (hasMaterial && !ignoreMeshMaterial) {
            shader.setVec3("material.specular", material.specular);
            shader.setFloat("material.shininess", material.shininess);
        }

        if (textures.empty()) {
            // Tell the shader this mesh has no texture, so it uses the .mtl or override color
            shader.setBool("hasTexture", false);
            if (hasMaterial && !ignoreMeshMaterial) {
                shader.setVec3("material.ambient", material.diffuse);
                shader.setVec3("material.diffuse", material.diffuse);
            }
        }
        else {
            shader.setBool("hasTexture", true);

            for (unsigned int i = 0; i < textures.size(); i++) {
                // Activate the proper texture unit before binding (GL_TEXTURE0, GL_TEXTURE1, ...)
                glActiveTexture(GL_TEXTURE0 + i);

                // Retrieve texture number (e.g. the "1" in texture_diffuse1)
                std::string number;
                std::string name = textures[i].type;
                if (name == "texture_diffuse")
                    number = std::to_string(diffuseNr++);
                else if (name == "texture_specular")
                    number = std::to_string(specularNr++);

                // Tell the shader which texture unit this sampler should read from
                shader.setInt((name + number).c_str(), i);

                // Bind the actual texture ID to the active texture unit
                glBindTexture(GL_TEXTURE_2D, textures[i].id);
            }
        }

        // Draw the mesh
        glBindVertexArray(VAO); // Tell OpenGL to use our mesh's settings
        glDrawElements(GL_TRIANGLES, static_cast<unsigned int>(indices.size()), GL_UNSIGNED_INT, 0); // Draw the triangles
        glBindVertexArray(0);   // Clean up (unbind)

        // Reset active texture unit back to default (good practice)
        glActiveTexture(GL_TEXTURE0);
    }

private:
    // Render data variables for the graphics card
    unsigned int VBO, EBO;

    // Initializes all the buffer objects and arrays
    void setupMesh() {
        // Create the buffers on the graphics card
        glGenVertexArrays(1, &VAO); // Vertex Array Object (The Manager)
        glGenBuffers(1, &VBO);      // Vertex Buffer Object (Holds the raw point data)
        glGenBuffers(1, &EBO);      // Element Buffer Object (Holds the connect-the-dots rules)

        // 1. Bind the VAO first, so it records our settings
        glBindVertexArray(VAO);

        // 2. Load data into the VBO
        glBindBuffer(GL_ARRAY_BUFFER, VBO);
        // We pass the size of the whole vector and a pointer to its first element
        glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(Vertex), &vertices[0], GL_STATIC_DRAW);

        // 3. Load data into the EBO
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, EBO);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(unsigned int), &indices[0], GL_STATIC_DRAW);

        // 4. Tell OpenGL how to read the Vertex struct we made above

        // Position attribute (starts at the beginning of the struct)
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)0);

        // Normal attribute (starts after the 3 floats of the Position)
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, Normal));

        // Texture Coordinates attribute (starts after Position and Normal)
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, TexCoords));

        // 5. Unbind the VAO so we don't accidentally mess up its settings later
        glBindVertexArray(0);
    }
};
#endif