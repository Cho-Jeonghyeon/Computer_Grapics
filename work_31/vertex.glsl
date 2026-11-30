#version 330 core
layout (location = 0) in vec3 vPosition;
layout (location = 1) in vec3 vColor;
layout (location = 2) in vec3 vNormal;
layout (location = 3) in vec2 vTexCoord;

uniform mat4 model;
uniform mat4 view;
uniform mat4 projection;
uniform bool backgroundPass;
out vec3 out_Color;
out vec3 FragPos;
out vec3 Normal;
out vec2 TexCoord;

void main()
{
    //--- 배경 사각형은 화면 좌표로 고정하고 도형의 회전은 적용하지 않는다.
    if (backgroundPass) {
        gl_Position = vec4(vPosition, 1.0);
        out_Color = vec3(1.0);
        FragPos = vPosition;
        Normal = vec3(0.0, 0.0, 1.0);
        TexCoord = vTexCoord;
        return;
    }
    //--- work_29와 같은 모델링 -> 뷰잉 -> 투영 변환을 사용한다.
    gl_Position = projection * view * model * vec4(vPosition, 1.0);
    out_Color = vColor;
    FragPos = vec3(model * vec4(vPosition, 1.0));
    //--- 회전/크기 변환 후에도 표면에 수직이 되도록 법선도 월드 공간으로 변환한다.
    Normal = mat3(transpose(inverse(model))) * vNormal;
    //--- 래스터화 과정에서 면 내부의 텍스처 좌표가 보간된다.
    TexCoord = vTexCoord;
}
