#version 330 core
out vec4 FragColor;

// Data received from the Vertex Shader
in vec3 FragPos;
in vec3 Normal;
in vec2 TexCoords;

// Material properties of the object
struct Material {
    vec3 ambient;
    vec3 diffuse;
    vec3 specular;
    float shininess;
};

// Light source properties
struct Light {
    vec3 position;
    vec3 ambient;
    vec3 diffuse;
    vec3 specular;
};

uniform Material material;
uniform Light light;
uniform vec3 viewPos; // Camera position in World Space

// Texture support
uniform sampler2D texture_diffuse1;
uniform bool hasTexture; // Fallback flag: true if mesh has a texture, false to use material color

void main() {

    // 1. Base color: sample from texture if available, otherwise use the material's diffuse color
    vec3 baseColor = hasTexture ? texture(texture_diffuse1, TexCoords).rgb : material.diffuse;

    // 2. Ambient lighting
    vec3 ambient = light.ambient * (hasTexture ? baseColor : material.ambient);

    // 3. Diffuse lighting (depends on angle between surface normal and light direction)
    vec3 norm = normalize(Normal);
    vec3 lightDir = normalize(light.position - FragPos);
    float diff = max(dot(norm, lightDir), 0.0);
    vec3 diffuse = light.diffuse * (diff * baseColor);

    // 4. Specular lighting (Blinn-Phong model using the halfway vector)
    vec3 viewDir = normalize(viewPos - FragPos);
    vec3 halfwayDir = normalize(lightDir + viewDir);
    float spec = pow(max(dot(norm, halfwayDir), 0.0), material.shininess);
    vec3 specular = light.specular * (spec * material.specular);

    // Combine all three lighting components
    vec3 result = ambient + diffuse + specular;
    FragColor = vec4(result, 1.0);
}