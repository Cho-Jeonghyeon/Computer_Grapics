#version 330 core
in vec3 out_Color;
in vec3 FragPos;
in vec3 Normal;
in vec2 TexCoord;
out vec4 FragColor;

uniform vec3 lightColor;
uniform vec3 lightPos;
uniform vec3 viewPos;
uniform int surfaceMode; // 0: 배경, 1: 좌표축, 2: 도형
uniform float opacity;
uniform sampler2D faceTexture;

void main()
{
    //--- 좌표축은 VBO에 저장한 색을 사용한다.
    if (surfaceMode == 0) {
        FragColor = texture(faceTexture, TexCoord);
        return;
    }
    if (surfaceMode == 1) {
        FragColor = vec4(out_Color, 1.0);
        return;
    }

    //--- 바인딩된 면의 이미지를 샘플링해 Phong 조명에 쓸 재질색을 얻는다.
    vec3 materialColor = texture(faceTexture, TexCoord).rgb * out_Color;
    //--- 강의의 Phong 조명: 주변광 + 산란반사 + 거울반사.
    vec3 ambient = 0.15 * lightColor;
    vec3 normalVector = normalize(Normal);
    vec3 lightDir = normalize(lightPos - FragPos);
    float diffuseLight = max(dot(normalVector, lightDir), 0.0);
    vec3 diffuse = diffuseLight * lightColor;
    vec3 viewDir = normalize(viewPos - FragPos);
    vec3 reflectDir = reflect(-lightDir, normalVector);
    float specularLight = 0.0;
    if (diffuseLight > 0.0)
        specularLight = pow(max(dot(viewDir, reflectDir), 0.0), 128.0);
    vec3 specular = 0.5 * specularLight * lightColor;
    vec3 result = (ambient + diffuse + specular) * materialColor;
    FragColor = vec4(result, opacity);
}
