#version 460

in vec3 normal;
in vec2 texcoord;
in vec4 lightSpacePos;

out vec4 FragColor;

uniform sampler2D albedo;
uniform sampler2D shadowMap;
uniform int useTexture = 1;
uniform vec3 baseColor = vec3(.8);

uniform vec3 lightDirection = vec3(0, -1, -1);
uniform vec3 lightColor = vec3(1.0);
uniform float ambientStrength = 0.15;

// renvoie 0.0 si le point est éclairé, 1.0 s'il est dans l'ombre
float ShadowFactor(vec3 n, vec3 toLight)
{
    // division perspective puis passage de [-1, 1] à [0, 1]
    vec3 p = lightSpacePos.xyz / lightSpacePos.w;
    p = p * 0.5 + 0.5;

    // hors de la zone vue par la lumière : on considère le point éclairé
    if (p.z > 1.0 || p.x < 0.0 || p.x > 1.0 || p.y < 0.0 || p.y > 1.0)
        return 0.0;

    // biais pour éviter l'"acné d'ombre" (plus grand quand la surface est rasante)
    float bias = max(0.005 * (1.0 - dot(n, toLight)), 0.001);

    // PCF : on moyenne 3x3 lectures pour adoucir le bord des ombres
    vec2 texel = 1.0 / vec2(textureSize(shadowMap, 0));
    float shadow = 0.0;
    for (int x = -1; x <= 1; x++)
    {
        for (int y = -1; y <= 1; y++)
        {
            float closestDepth = texture(shadowMap, p.xy + vec2(x, y) * texel).r;
            shadow += (p.z - bias > closestDepth) ? 1.0 : 0.0;
        }
    }
    return shadow / 9.0;
}

void main() {
    vec3 n = normalize(normal);
    vec3 lightDir = normalize(lightDirection);
    vec3 toLight = -lightDir;
    float cosTheta = max(.0f, dot(n, toLight));
    vec3 albedoColor = useTexture != 0 ? texture(albedo, texcoord).xyz : baseColor;

    float shadow = ShadowFactor(n, toLight);

    // ambiant (jamais dans le noir total) + diffus, atténué par l'ombre
    vec3 color = (ambientStrength + (1.0 - shadow) * cosTheta) * lightColor * albedoColor;

    FragColor = vec4(color, 1.0);
}