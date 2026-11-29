#version 330 core

in vec3 FragPos;
in vec3 Normal;
in vec2 TexCoords;
in vec4 VertColor;

out vec4 FragColor;

struct DirLight {
    vec3 direction;
    vec3 ambient;
    vec3 diffuse;
    vec3 specular;
};

struct PointLight {
    vec3 position;
    vec3 ambient;
    vec3 diffuse;
    vec3 specular;
    float constant;
    float linear;
    float quadratic;
    int enabled;
};

// Material uniforms (glTF PBR)
uniform sampler2D baseColorMap;
uniform int hasBaseColorMap;
uniform vec4 baseColorFactor;

uniform sampler2D emissiveMap;
uniform int hasEmissiveMap;
uniform vec3 emissiveFactor;

uniform float metallicFactor;
uniform float roughnessFactor;
uniform int isAlphaBlend;

// Gameplay visual feedback uniforms
uniform vec3 tintColor;
uniform vec3 glowColor;

// Lighting & camera
uniform vec3 viewPos;
uniform vec3 skyAmbient;
uniform vec3 groundAmbient;
uniform DirLight dirLight;
uniform PointLight pointLights[4];

vec3 CalcDirLight(DirLight light, vec3 N, vec3 V, vec3 albedo, float specStrength, float shininess)
{
    vec3 L = normalize(-light.direction);
    float diff = max(dot(N, L), 0.0);

    vec3 H = normalize(L + V);
    float spec = pow(max(dot(N, H), 0.0), shininess) * specStrength;

    vec3 diffuse = light.diffuse * diff * albedo;
    vec3 specular = light.specular * spec;
    return diffuse + specular;
}

vec3 CalcPointLight(PointLight light, vec3 N, vec3 fragPos, vec3 V, vec3 albedo, float specStrength, float shininess)
{
    if (light.enabled == 0)
        return vec3(0.0);

    vec3 toLight = light.position - fragPos;
    float dist = length(toLight);
    vec3 L = toLight / max(dist, 0.0001);

    float diff = max(dot(N, L), 0.0);
    vec3 H = normalize(L + V);
    float spec = pow(max(dot(N, H), 0.0), shininess) * specStrength;

    float attenuation = 1.0 / (light.constant + light.linear * dist + light.quadratic * dist * dist);

    vec3 ambient = light.ambient * albedo * attenuation;
    vec3 diffuse = light.diffuse * diff * albedo * attenuation;
    vec3 specular = light.specular * spec * attenuation;
    return ambient + diffuse + specular;
}

void main()
{
    vec4 texSample = vec4(1.0);
    if (hasBaseColorMap != 0)
    {
        texSample = texture(baseColorMap, TexCoords);
        // Convert sRGB PNG texture to linear space for accurate lighting
        texSample.rgb = pow(max(texSample.rgb, vec3(0.0)), vec3(2.2));
    }

    float alpha = texSample.a * baseColorFactor.a * VertColor.a;
    if (isAlphaBlend != 0 && alpha < 0.12)
        discard;

    // Combine linear baseColorFactor, texture, vertex color, and gameplay tint
    vec3 albedo = texSample.rgb * baseColorFactor.rgb * VertColor.rgb * tintColor;

    vec3 N = normalize(Normal);
    if (!gl_FrontFacing)
        N = -N;

    vec3 V = normalize(viewPos - FragPos);

    float rough = clamp(roughnessFactor, 0.08, 1.0);
    float shininess = mix(96.0, 8.0, rough);
    float specStrength = mix(0.35, 0.05, rough) + metallicFactor * 0.35;

    // Hemisphere ambient ensures models never turn pitch black on shadowed faces
    float hemiMix = clamp(N.y * 0.5 + 0.5, 0.0, 1.0);
    vec3 hemiAmbient = mix(groundAmbient, skyAmbient, hemiMix) * albedo;
    vec3 result = hemiAmbient + dirLight.ambient * albedo;

    result += CalcDirLight(dirLight, N, V, albedo, specStrength, shininess);

    for (int i = 0; i < 4; ++i)
    {
        result += CalcPointLight(pointLights[i], N, FragPos, V, albedo, specStrength, shininess);
    }

    // Emissive contribution (e.g. lanterns in modeloEcenario.glb)
    vec3 emissive = emissiveFactor;
    if (hasEmissiveMap != 0)
    {
        vec3 emTex = texture(emissiveMap, TexCoords).rgb;
        emTex = pow(max(emTex, vec3(0.0)), vec3(2.2));
        if (length(emissive) < 0.001)
            emissive = emTex;
        else
            emissive *= emTex;
    }
    result += emissive + glowColor;

    // Soft tone mapping + gamma encoding back to sRGB
    result = result / (result + vec3(0.35));
    result *= 1.32;
    result = clamp(result, 0.0, 1.0);
    result = pow(result, vec3(1.0 / 2.2));

    FragColor = vec4(result, alpha);
}
