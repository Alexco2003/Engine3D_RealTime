#version 330 core
layout (location = 0) in vec3 aPos; 
layout (location = 1) in vec3 aNormal;
layout (location = 2) in vec2 aTexCoords;

// Data passed to the Fragment Shader
out vec3 FragPos;
out vec3 Normal;
out vec2 TexCoords;

uniform mat4 model;
uniform mat4 view;
uniform mat4 projection;

void main() {

    // 1. Convert vertex position from Local Space to World Space
    FragPos = vec3(model * vec4(aPos, 1.0));

    // 2. Transform the normal using the Normal Matrix (transpose of the inverse of model)
    // This prevents normals from distorting if the object is scaled non-uniformly
    Normal = mat3(transpose(inverse(model))) * aNormal;

    // 3. Forward texture coordinates to the fragment shader
    TexCoords = aTexCoords;

    // 4. Final vertex position in Clip Space
    gl_Position = projection * view * vec4(FragPos, 1.0);

}