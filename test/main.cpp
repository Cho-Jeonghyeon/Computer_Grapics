#define NOMINMAX
#include <Windows.h>
#include <gl/glew.h>
#include <gl/glfw3.h>
#include <gl/glm/glm.hpp>
#include <gl/glm/gtc/matrix_transform.hpp>
#include <iostream>
#include <fstream>
#include <sstream>
#include <filesystem>
#include <algorithm>
#include <cmath>

#define WIDTH 1920
#define HEIGHT 1080

using namespace std;

GLuint shaderProgramID = 0;
GLuint vao = 0, vbo = 0;
int screenWidth = WIDTH, screenHeight = HEIGHT;

// 팔을 앞뒤로 흔들 수 있는 범위는 -60도부터 +60도까지다.
const float MAX_SWING = 60.0f;
const int MAX_SLIDE_STEPS = 5;

struct ArmState {
    // 막대의 바깥쪽에서 가운데 쪽으로 몇 칸 옮겼는지 저장한다.
    int slideSteps = 0;
    bool swinging = false;
    // angle은 팔의 현재 각도, direction은 다음 프레임에 각도를 늘릴지 줄일지이다.
    float angle = 0.0f;
    float direction = 1.0f;
};

struct CraneState {
    ArmState arms[2];
    int selectedArm = 0;
    // spinDirection은 기둥을 도는 방향, columnAngle은 지금까지 돌아간 각도다.
    int spinDirection = 0;
    float columnAngle = 0.0f;
    // 양팔을 옆으로 얼마나 벌릴지 정하는 각도. 팔의 앞뒤 왕복 각도와 별개다.
    float spreadAngle = 0.0f;
    bool cameraOrbit = false;
    glm::vec3 cameraPosition{ 3.5f, 3.1f, 5.7f };
};

CraneState crane;

//--- 셰이더 파일 읽기, 컴파일, 프로그램 연결
string filetobuf(const char* name)
{
    wchar_t exePath[32768];
    DWORD length = GetModuleFileNameW(nullptr, exePath, 32768);
    ifstream file;
    if (length > 0 && length < 32768)
        file.open(filesystem::path(exePath).parent_path() / name);
    if (!file.is_open()) {
        file.clear();
        file.open(name);
    }
    if (!file) {
        cerr << "Cannot open shader: " << name << endl;
        return "";
    }
    ostringstream buffer;
    buffer << file.rdbuf();
    return buffer.str();
}

GLuint MakeShader(const char* name, GLenum type)
{
    string sourceText = filetobuf(name);
    if (sourceText.empty()) return 0;
    const char* source = sourceText.c_str();
    GLuint shader = glCreateShader(type);

    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);

    GLint result;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &result);
    if (!result) {
        char log[2048];
        glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
        cerr << name << ": " << log << endl;
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

bool InitShader()
{
    GLuint vertexShader = MakeShader("vertex.glsl", GL_VERTEX_SHADER);
    GLuint fragmentShader = MakeShader("fragment.glsl", GL_FRAGMENT_SHADER);
    if (!vertexShader || !fragmentShader) {
        if (vertexShader) glDeleteShader(vertexShader);
        if (fragmentShader) glDeleteShader(fragmentShader);
        return false;
    }
    shaderProgramID = glCreateProgram();
    glAttachShader(shaderProgramID, vertexShader);
    glAttachShader(shaderProgramID, fragmentShader);

    glLinkProgram(shaderProgramID);

    glDeleteShader(vertexShader);
    glDeleteShader(fragmentShader);
    GLint result;
    glGetProgramiv(shaderProgramID, GL_LINK_STATUS, &result);
    if (!result) {
        char log[2048];
        glGetProgramInfoLog(shaderProgramID, sizeof(log), nullptr, log);
        cerr << "Shader link failed: " << log << endl;
    }
    return result == GL_TRUE;
}

//--- 크레인 부품에 공통으로 사용할 정육면체 정점 36개
void InitBuffer()
{
    const GLfloat positions[][3] = {
        //--- 앞면
        {-0.5f,-0.5f, 0.5f}, { 0.5f,-0.5f, 0.5f}, { 0.5f, 0.5f, 0.5f},
        {-0.5f,-0.5f, 0.5f}, { 0.5f, 0.5f, 0.5f}, {-0.5f, 0.5f, 0.5f},
        //--- 뒷면
        { 0.5f,-0.5f,-0.5f}, {-0.5f,-0.5f,-0.5f}, {-0.5f, 0.5f,-0.5f},
        { 0.5f,-0.5f,-0.5f}, {-0.5f, 0.5f,-0.5f}, { 0.5f, 0.5f,-0.5f},
        //--- 왼쪽 면
        {-0.5f,-0.5f,-0.5f}, {-0.5f,-0.5f, 0.5f}, {-0.5f, 0.5f, 0.5f},
        {-0.5f,-0.5f,-0.5f}, {-0.5f, 0.5f, 0.5f}, {-0.5f, 0.5f,-0.5f},
        //--- 오른쪽 면
        { 0.5f,-0.5f, 0.5f}, { 0.5f,-0.5f,-0.5f}, { 0.5f, 0.5f,-0.5f},
        { 0.5f,-0.5f, 0.5f}, { 0.5f, 0.5f,-0.5f}, { 0.5f, 0.5f, 0.5f},
        //--- 윗면
        {-0.5f, 0.5f, 0.5f}, { 0.5f, 0.5f, 0.5f}, { 0.5f, 0.5f,-0.5f},
        {-0.5f, 0.5f, 0.5f}, { 0.5f, 0.5f,-0.5f}, {-0.5f, 0.5f,-0.5f},
        //--- 아랫면
        {-0.5f,-0.5f,-0.5f}, { 0.5f,-0.5f,-0.5f}, { 0.5f,-0.5f, 0.5f},
        {-0.5f,-0.5f,-0.5f}, { 0.5f,-0.5f, 0.5f}, {-0.5f,-0.5f, 0.5f},
    };

    glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);
    glGenBuffers(1, &vbo);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(positions), positions, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, nullptr);
    glEnableVertexAttribArray(0);
}

//--- 같은 정육면체에 부품별 변환과 면 색을 적용한다.
void DrawCube(GLint modelLoc, const glm::mat4& model, const glm::vec3& color)
{
    const float faceShade[] = { 1.0f, 0.75f, 0.82f, 0.92f, 1.15f, 0.65f };
    glUniformMatrix4fv(modelLoc, 1, GL_FALSE, &model[0][0]);
    for (int face = 0; face < 6; ++face) {
        const glm::vec3 faceColor = glm::min(color * faceShade[face], glm::vec3(1.0f));
        glVertexAttrib3f(1, faceColor.r, faceColor.g, faceColor.b);
        glDrawArrays(GL_TRIANGLES, face * 6, 6);
    }
}

// [크레인 변환] 기둥 → 위 몸체 → 두 관절 → 팔과 손.
void DrawCrane(GLint modelLoc)
{
    // I는 아무 변환도 하지 않는 단위행렬이다. 여기서 이동 T, 회전 R, 크기 S를 따로 만든다.
    // 정점에 T * R * S를 곱하면 오른쪽부터 크기 조절 → 회전 → 이동 순서로 적용된다.
    const glm::mat4 I(1.0f);
    const float columnHeight = 2.05f;
    const float armLength = 0.92f;
    const float handHeight = 0.13f;

    // [바닥] scale의 세 숫자는 가로(X), 높이(Y), 깊이(Z)에 곱하는 배율이다.
    // 바닥의 두께가 0.12라 중심을 0.06 내리면 윗면이 y = 0에 딱 놓인다.
    const glm::mat4 TFloor = glm::translate(I, glm::vec3(0.0f, -0.06f, 0.0f));
    const glm::mat4 SFloor = glm::scale(I, glm::vec3(7.0f, 0.12f, 7.0f));
    DrawCube(modelLoc, TFloor * SFloor, glm::vec3(0.37f, 0.43f, 0.50f));

    // [기둥] rotate(기준 행렬, 라디안 각도, 회전축 방향). (0, 1, 0)은 세로인 Y축이다.
    // radians()는 도 단위로 저장한 columnAngle을 rotate()가 받는 라디안으로 바꾼다.
    // 이 Ry를 위쪽 부품에도 쓰므로 기둥을 돌리면 저울 전체가 함께 돈다.
    const glm::mat4 Ry = glm::rotate(I, glm::radians(crane.columnAngle), glm::vec3(0, 1, 0));
    // 기둥 중심을 높이의 절반만큼 올리면 밑면은 y = 0, 윗면은 y = columnHeight가 된다.
    const glm::mat4 TColumn = glm::translate(I, glm::vec3(0.0f, columnHeight / 2.0f, 0.0f));
    const glm::mat4 SColumn = glm::scale(I, glm::vec3(0.26f, columnHeight, 0.34f));
    DrawCube(modelLoc, Ry * TColumn * SColumn, glm::vec3(0.40f, 0.58f, 0.77f));

    // 오른팔이 안으로 오면 오른쪽이 올라간다. 왼팔은 반대 부호다.
    // [위 몸체] beam은 기둥 위에 얹힌 긴 가로 막대다.
    // 오른팔과 왼팔의 이동 단계 차이가 한 칸 날 때마다 막대를 2.8도 기울인다.
    const float beamAngle = 2.8f * (crane.arms[1].slideSteps - crane.arms[0].slideSteps);
    // TBeam은 막대 중심을 기둥 꼭대기에 올린다. RzBeam은 Z축으로 막대 양쪽을 올리고 내린다.
    // SBeam의 3.6, 0.20, 0.36은 단위 큐브로 만드는 막대의 길이, 두께, 깊이다.
    const glm::mat4 TBeam = glm::translate(I, glm::vec3(0.0f, columnHeight, 0.0f));
    const glm::mat4 RzBeam = glm::rotate(I, glm::radians(beamAngle), glm::vec3(0, 0, 1));
    const glm::mat4 SBeam = glm::scale(I, glm::vec3(3.6f, 0.20f, 0.36f));
    // beam은 막대에 붙은 점이 움직인 뒤 월드에서 어디에 있는지 알려주는 행렬이다.
    // 막대 자체를 그릴 때는 SBeam도 곱한다. 팔을 붙일 점의 좌표에는 이미 실제 거리가 들어 있다.
    const glm::mat4 beam = Ry * TBeam * RzBeam;
    DrawCube(modelLoc, beam * SBeam, glm::vec3(0.84f, 0.57f, 0.24f));

    // [팔 윗끝에서 회전] 팔 길이를 0.92로 만들면 윗끝은 중심보다 0.46 위에 있다.
    // 팔을 0.46 내리면 윗끝이 원점에 온다. 이후 회전하면 윗끝은 그대로고 아랫끝이 움직인다.
    // SArm과 SHand는 같은 단위 큐브를 각각 팔과 손의 크기로 늘린다.
    const glm::mat4 TArmCenter = glm::translate(I, glm::vec3(0.0f, -armLength / 2.0f, 0.0f));
    const glm::mat4 SArm = glm::scale(I, glm::vec3(0.14f, armLength, 0.18f));
    const glm::mat4 SHand = glm::scale(I, glm::vec3(0.62f, handHeight, 0.50f));

    for (int side = 0; side < 2; ++side) {
        const ArmState& arm = crane.arms[side];
        const float sign = side == 0 ? -1.0f : 1.0f;
        // jointX는 막대 중심에서 팔의 윗끝을 붙일 자리까지의 X 거리다.
        // 왼쪽은 -, 오른쪽은 +. 0칸이면 중심에서 1.50, 한 칸 안으로 넣으면 1.35 떨어져 있다.
        const float jointX = sign * (1.50f - 0.15f * arm.slideSteps);
        // [막대 → 팔] 관절은 팔 윗끝이 매달린 점이다. -0.10은 막대 두께 0.20의 절반만큼 아래다.
        // 막대 기준으로 찍은 이 점에 beam을 곱하면 막대가 기울고 돌고 난 뒤의 월드 좌표가 나온다.
        // vec4의 마지막 1은 위치를 뜻한다. 그래서 회전과 함께 평행이동도 적용된다.
        const glm::vec3 jointPosition = glm::vec3(beam * glm::vec4(jointX, -0.10f, 0.0f, 1.0f));

        // 관절 위치는 위 몸체를 따라간다. 팔은 기둥의 Y 회전만 물려받아 정지하면 수직이다.
        // TJoint는 팔 윗끝을 방금 구한 관절의 월드 위치에 붙인다.
        // RzSpread는 양팔을 좌우로 벌리고, RxSwing은 팔을 앞뒤로 흔든다.
        const glm::mat4 TJoint = glm::translate(I, jointPosition);
        const glm::mat4 RzSpread = glm::rotate(I, glm::radians(sign * crane.spreadAngle), glm::vec3(0, 0, 1));
        const glm::mat4 RxSwing = glm::rotate(I, glm::radians(arm.angle), glm::vec3(1, 0, 0));
        // joint는 팔 윗끝을 원점으로 잡은 좌표를 월드로 옮기는 행렬이다.
        // 오른쪽부터 앞뒤로 흔들기 → 옆으로 벌리기 → 기둥 방향으로 돌리기 → 관절 위치에 붙이기다.
        // 막대 기울기는 이미 관절 위치에 들어 있다. 팔의 방향에는 그 기울기를 적용하지 않는다.
        const glm::mat4 joint = TJoint * Ry * RzSpread * RxSwing;
        DrawCube(modelLoc, joint * TArmCenter * SArm, glm::vec3(0.77f, 0.80f, 0.85f));

        // 손의 위치는 팔 끝에서 계산하고, 방향에는 Y 회전만 남겨 XZ 평면과 평행하게 둔다.
        // [팔 → 손] tip은 손이 붙을 자리인 팔 아랫끝의 월드 좌표다.
        // 팔 윗끝에서 아래로 0.92만큼 간 점에 joint를 곱하면 팔이 흔들린 뒤의 끝 위치가 나온다.
        const glm::vec3 tip = glm::vec3(joint * glm::vec4(0.0f, -armLength, 0.0f, 1.0f));
        // 손의 중심을 팔 끝보다 손 두께의 절반만큼 내린다. 그러면 손 윗면이 팔 끝에 닿는다.
        const glm::vec3 handCenter = tip - glm::vec3(0.0f, handHeight / 2.0f, 0.0f);
        const glm::mat4 THand = glm::translate(I, handCenter);
        const glm::vec3 handColor = side == crane.selectedArm
            ? glm::vec3(0.96f, 0.34f, 0.12f)
            : glm::vec3(0.28f, 0.71f, 0.65f);
        // 손은 tip에서 구한 위치로 이동하고 방향에는 Ry만 적용한다.
        // 팔의 앞뒤 기울기와 좌우 벌어짐은 손 위치에 반영된다. 손의 윗면은 수평을 유지한다.
        DrawCube(modelLoc, THand * Ry * SHand, handColor);
    }
}

void DrawScene()
{
    if (screenWidth <= 0 || screenHeight <= 0) return;
    glViewport(0, 0, screenWidth, screenHeight);
    glClearColor(0.12f, 0.17f, 0.22f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glUseProgram(shaderProgramID);
    glBindVertexArray(vao);

    // 창의 가로를 세로로 나눈 비율. 창 전체에 그릴 때 늘어져 보이지 않도록 투영에 넘긴다.
    const float aspect = static_cast<float>(screenWidth) / screenHeight;
    const glm::mat4 view = glm::lookAt(crane.cameraPosition, glm::vec3(0.0f, 1.1f, 0.0f), glm::vec3(0, 1, 0));
    //카메라가 어디에 있나?, 카메라가 어느 점을 바라보나? 어느 방향을 화면의 위로 삼을까?
    // 현재 카메라는 cameraPosition에서 (0, 1.1, 0)을 바라보고, 월드 Y축을 화면 위쪽의 기준으로 삼는다.
    // perspective(세로 시야각, 창의 가로/세로 비율, 가까운 자름 거리, 먼 자름 거리).
    // 37도를 키우면 더 넓게 보인다. 0.1과 40은 카메라의 시선 방향으로 잰 깊이 범위다.
    const glm::mat4 projection = glm::perspective(glm::radians(37.0f), aspect, 0.1f, 40.0f);
    const GLint modelLoc = glGetUniformLocation(shaderProgramID, "model");
    const GLint viewLoc = glGetUniformLocation(shaderProgramID, "view");
    const GLint projectionLoc = glGetUniformLocation(shaderProgramID, "projection");
    // 모든 부품이 같은 카메라와 투영을 쓰므로 view와 projection은 여기서 한 번 보낸다.
    // 부품마다 달라지는 model은 DrawCube에서 보낸다. 정점 셰이더는 P * V * M을 적용한다.
    glUniformMatrix4fv(viewLoc, 1, GL_FALSE, &view[0][0]);
    glUniformMatrix4fv(projectionLoc, 1, GL_FALSE, &projection[0][0]);
    DrawCrane(modelLoc);
}

void SetArmSwing(ArmState& arm, bool swinging)
{
    if (arm.swinging == swinging) return;
    arm.swinging = swinging;
    arm.angle = 0.0f;
    arm.direction = 1.0f;
}

void MoveCameraZ(float distance)
{
    glm::vec3 position = crane.cameraPosition;
    // 더하는 값은 월드 Z 방향 이동량이다. 카메라가 바라보는 점은 DrawScene에서 고정한다.
    position.z += distance;
    const float radius = glm::length(glm::vec2(position.x, position.z));
    if (radius >= 2.5f && radius <= 15.0f) crane.cameraPosition = position;
}

//--- 한 번 누를 때 한 번 바뀌는 명령을 처리한다.
void KeyCallback(GLFWwindow* window, int key, int, int action, int)
{
    if (action != GLFW_PRESS) return;
    int& slideSteps = crane.arms[crane.selectedArm].slideSteps;
    switch (key) {
    case GLFW_KEY_1: SetArmSwing(crane.arms[0], true); break;
    case GLFW_KEY_2: SetArmSwing(crane.arms[0], false); break;
    case GLFW_KEY_3: SetArmSwing(crane.arms[1], true); break;
    case GLFW_KEY_4: SetArmSwing(crane.arms[1], false); break;
    case GLFW_KEY_L: crane.selectedArm = 0; break;
    case GLFW_KEY_R: crane.selectedArm = 1; break;
    case GLFW_KEY_RIGHT: slideSteps = min(slideSteps + 1, MAX_SLIDE_STEPS); break;
    case GLFW_KEY_LEFT: slideSteps = max(slideSteps - 1, 0); break;
    case GLFW_KEY_EQUAL:
    case GLFW_KEY_KP_ADD: MoveCameraZ(0.35f); break;
    case GLFW_KEY_MINUS:
    case GLFW_KEY_KP_SUBTRACT: MoveCameraZ(-0.35f); break;
    case GLFW_KEY_O: crane.cameraOrbit = !crane.cameraOrbit; break;
    case GLFW_KEY_S: crane = CraneState{}; break;
    case GLFW_KEY_Q: glfwSetWindowShouldClose(window, true); break;
    }
}

void InputProcess(GLFWwindow* window)
{
    //--- 5 또는 6을 누르는 동안 기둥을 회전시킨다.
    const bool positive = glfwGetKey(window, GLFW_KEY_5) == GLFW_PRESS;
    const bool negative = glfwGetKey(window, GLFW_KEY_6) == GLFW_PRESS;
    crane.spinDirection = static_cast<int>(positive) - static_cast<int>(negative);
}

// [시간 갱신] 팔 왕복, 기둥 회전과 벌어짐, 카메라 공전.
void UpdateAnimation(float dt)
{
    for (ArmState& arm : crane.arms) {
        if (!arm.swinging) continue;
        // 85는 초당 회전하는 각도다. dt초만큼 진행하며, 60도를 넘긴 만큼 반대로 접어 돌아온다.
        arm.angle += arm.direction * 85.0f * dt;
        if (arm.angle >= MAX_SWING) {
            arm.angle = 2.0f * MAX_SWING - arm.angle;
            arm.direction = -1.0f;
        }
        else if (arm.angle <= -MAX_SWING) {
            arm.angle = -2.0f * MAX_SWING - arm.angle;
            arm.direction = 1.0f;
        }
    }

    // fmod(이번 프레임의 새 각도, 360)는 360도로 나눈 실수 나머지다. 예를 들어 361도는 1도가 된다.
    // 80은 초당 회전각이고, spinDirection이 0이면 직전에 돌아간 자세에서 멈춘다.
    crane.columnAngle = fmod(crane.columnAngle + crane.spinDirection * 80.0f * dt, 360.0f);
    // 기둥을 돌리는 동안 팔 벌어짐을 최대 26도까지 늘리고, 키를 놓으면 0도까지 줄인다.
    const float spreadStep = 100.0f * dt;
    if (crane.spinDirection != 0) crane.spreadAngle = min(26.0f, crane.spreadAngle + spreadStep);
    else crane.spreadAngle = max(0.0f, crane.spreadAngle - spreadStep);

    if (crane.cameraOrbit) {
        const glm::mat4 I(1.0f);
        const glm::mat4 Ry = glm::rotate(I, glm::radians(40.0f * dt), glm::vec3(0, 1, 0));
        // 카메라가 있는 점을 Y축으로 조금씩 돌린다. 높이는 유지되고 XZ 위치가 원을 그린다.
        crane.cameraPosition = glm::vec3(Ry * glm::vec4(crane.cameraPosition, 1.0f));
    }
}

int main()
{
    //--- GLFW, OpenGL 컨텍스트, GLEW 초기화
    if (!glfwInit()) return -1;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    GLFWwindow* window = glfwCreateWindow(WIDTH, HEIGHT, "Balance Crane", nullptr, nullptr);
    if (!window) { glfwTerminate(); return -1; }
    glfwMakeContextCurrent(window);
    glewExperimental = GL_TRUE;
    if (glewInit() != GLEW_OK) {
        glfwDestroyWindow(window); glfwTerminate(); return -1;
    }
    if (!InitShader()) {
        if (shaderProgramID) glDeleteProgram(shaderProgramID);
        glfwDestroyWindow(window); glfwTerminate(); return -1;
    }
    InitBuffer();
    glEnable(GL_DEPTH_TEST);
    glfwSwapInterval(1);
    glfwSetKeyCallback(window, KeyCallback);

    //--- 창의 실제 그리기 영역 크기를 기록한다.
    glfwSetFramebufferSizeCallback(window, [](GLFWwindow*, int width, int height) {
        screenWidth = width;
        screenHeight = height;
        });
    glfwGetFramebufferSize(window, &screenWidth, &screenHeight);

    //--- 메인 루프
    double previousTime = glfwGetTime();
    while (!glfwWindowShouldClose(window)) {
        double currentTime = glfwGetTime();
        //--- 창을 끌거나 중단했다 돌아왔을 때 한 번에 멀리 움직이지 않도록 제한한다.
        const float deltaTime = min(float(currentTime - previousTime), 0.05f);
        previousTime = currentTime;
        glfwPollEvents();
        InputProcess(window);
        UpdateAnimation(deltaTime);
        DrawScene();
        glfwSwapBuffers(window);
    }
    glDeleteBuffers(1, &vbo);
    glDeleteVertexArrays(1, &vao);
    glDeleteProgram(shaderProgramID);
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}





/*
fragment.glsl

#version 330 core
in vec3 out_Color;
out vec4 FragColor;

void main()
{
    FragColor = vec4(out_Color, 1.0);
}


*/

/*
vertex.glsl

#version 330 core
layout (location = 0) in vec3 vPosition;
layout (location = 1) in vec3 vColor;

uniform mat4 model;
uniform mat4 view;
uniform mat4 projection;
out vec3 out_Color;

void main()
{
    //--- 모델링 → 뷰잉 → 투영 순서로 적용한다.
    gl_Position = projection * view * model * vec4(vPosition, 1.0);
    out_Color = vColor;
}

*/




/*
1. 지정한 위치에서 자기 중심으로 회전하는 경우
예상 문제는 “육면체를 오른쪽에 배치하고 그 자리에서 Y축으로 회전시켜라.”
{
    const glm::mat4 S = glm::scale(I, glm::vec3(1.2f, 0.3f, 0.4f));
    const glm::mat4 Ry = glm::rotate(I, glm::radians(30.0f), glm::vec3(0, 1, 0));
    const glm::mat4 T = glm::translate(I, glm::vec3(0.8f, 0.5f, 0.0f));

    // 크기 조절 → 자기 중심에서 회전 → 중심을 (0.8, 0.5, 0)에 놓기
    DrawCube(modelLoc, T * Ry * S, glm::vec3(0.3f, 0.6f, 0.9f));
}

바꿀 곳은 세 군데. 크기는 S, 위치는 T, 각도와 축은 Ry. 기둥을 바닥에 세우려면 T의 Y를 기둥 높이의 절반으로 잡으면 돼.
2. 막대의 한쪽 끝을 고정하고 회전하는 경우
예상 문제는 “문이나 막대의 왼쪽 끝을 경첩에 붙여서 회전시켜라.”
{
    const float length = 1.4f;

    const glm::mat4 S = glm::scale(I, glm::vec3(length, 0.15f, 0.2f));
    const glm::mat4 TOffset = glm::translate(I, glm::vec3(length / 2.0f, 0, 0));
    const glm::mat4 Rz = glm::rotate(I, glm::radians(30.0f), glm::vec3(0, 0, 1));
    const glm::mat4 THinge = glm::translate(I, glm::vec3(-0.6f, 0.8f, 0.0f));

    // 막대의 왼쪽 끝을 원점에 맞춘 뒤 회전하고, 그 끝을 경첩에 붙인다.
    DrawCube(modelLoc, THinge * Rz * TOffset * S, glm::vec3(0.9f, 0.5f, 0.2f));
}

길이가 1.4면 처음에 양 끝은 -0.7, +0.7이야. **오른쪽으로 0.7 밀면 왼쪽 끝이 0**에 와서 그 끝을 중심으로 돌릴 수 있어. 실제 문처럼 가로 방향으로 열리게 하려면 Rz 대신 Y축 회전을 쓰면 돼.
3. 떨어진 축을 중심으로 공전하는 경우
예상 문제는 “육면체가 기둥을 중심으로 일정 거리에서 돌게 하라.”
{
    const glm::mat4 S = glm::scale(I, glm::vec3(0.3f));
    const glm::mat4 TOffset = glm::translate(I, glm::vec3(1.2f, 0, 0));
    const glm::mat4 Ry = glm::rotate(I, glm::radians(45.0f), glm::vec3(0, 1, 0));
    const glm::mat4 TPivot = glm::translate(I, glm::vec3(0.0f, 0.8f, 0.0f));

    // 먼저 1.2만큼 떨어뜨리고 회전해서, 기둥 주위를 반지름 1.2로 돈다.
    DrawCube(modelLoc, TPivot * Ry * TOffset * S, glm::vec3(0.3f, 0.8f, 0.5f));
}

1번과의 차이는 이동과 회전 순서야. 1번은 회전한 뒤 위치를 정해서 자기 자리에서 돌아. 여기는 떨어뜨린 뒤 회전하니까 육면체의 중심 위치 자체가 원을 그려.
4. 부모가 돌면 자식도 위치와 방향을 함께 따라가는 경우
예상 문제는 “가로 막대를 기울이면 끝에 붙은 육면체도 함께 기울게 하라.”
{
    const glm::mat4 TParent = glm::translate(I, glm::vec3(0.0f, 1.0f, 0.0f));
    const glm::mat4 RParent =
        glm::rotate(I, glm::radians(25.0f), glm::vec3(0, 0, 1));
    const glm::mat4 parent = TParent * RParent;

    const glm::mat4 SBeam = glm::scale(I, glm::vec3(2.0f, 0.15f, 0.25f));
    DrawCube(modelLoc, parent * SBeam, glm::vec3(0.9f, 0.6f, 0.2f));

    // 막대 중심에서 오른쪽으로 1.0 떨어진 자리에 작은 육면체를 붙인다.
    const glm::mat4 TChild = glm::translate(I, glm::vec3(1.0f, 0, 0));
    const glm::mat4 SChild = glm::scale(I, glm::vec3(0.25f));
    DrawCube(modelLoc, parent * TChild * SChild, glm::vec3(0.3f, 0.7f, 0.9f));
}

핵심은 두 부품이 parent를 공유한다는 것이야. 자식의 1.0은 막대 중심에서 잰 실제 거리라, 막대를 그릴 때의 크기 SBeam은 자식 행렬에 곱하지 않아.
5. 팔 끝을 따라가면서 수평을 유지하는 경우
예상 문제는 “팔이 흔들려도 끝에 붙은 접시는 수평을 유지하라.”
{
    const float armLength = 0.9f;
    const float handHeight = 0.12f;

    const glm::mat4 TJoint = glm::translate(I, glm::vec3(0.6f, 1.6f, 0.0f));
    const glm::mat4 Rx = glm::rotate(I, glm::radians(35.0f), glm::vec3(1, 0, 0));
    const glm::mat4 joint = TJoint * Rx;

    // 팔 윗끝을 관절에 붙이고, 그 윗끝을 중심으로 팔을 흔든다.
    const glm::mat4 TArm = glm::translate(I, glm::vec3(0, -armLength / 2.0f, 0));
    const glm::mat4 SArm = glm::scale(I, glm::vec3(0.12f, armLength, 0.12f));
    DrawCube(modelLoc, joint * TArm * SArm, glm::vec3(0.7f, 0.7f, 0.8f));

    // 회전한 팔의 아랫끝 위치를 구한다.
    const glm::vec3 tip = glm::vec3(joint * glm::vec4(0, -armLength, 0, 1));

    // 손의 윗면이 팔 끝에 닿게 중심을 조금 내린다.
    const glm::mat4 THand =
        glm::translate(I, tip - glm::vec3(0, handHeight / 2.0f, 0));
    const glm::mat4 SHand = glm::scale(I, glm::vec3(0.5f, handHeight, 0.5f));

    // 손은 계산한 위치에 놓고 수평 자세로 그린다.
    DrawCube(modelLoc, THand * SHand, glm::vec3(0.9f, 0.4f, 0.2f));
}

*/