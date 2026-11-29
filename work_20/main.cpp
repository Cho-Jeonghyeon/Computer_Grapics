#define NOMINMAX
#include <Windows.h>
#include <gl/glew.h>
#include <gl/glfw3.h>
#include <gl/glm/glm.hpp>
#include <gl/glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <fstream>
#include <sstream>
#include <filesystem>

#define WIDTH 1920
#define HEIGHT 1080

using namespace std;

GLuint shaderProgramID = 0;
GLuint vao = 0, vbo[2] = {};
int screenWidth = WIDTH, screenHeight = HEIGHT;

//--- 상자 다섯 개가 한 경로에서 서로 같은 간격으로 움직이도록 상태를 둔다.
// [20-01: 경로 규격과 장면 상태] -> 맨 아래 같은 번호 설명 참고.
constexpr float PI = 3.1415926535f;
constexpr float BELT_Y = 0.78f;
constexpr float BOX_SIZE = 0.58f;
constexpr float TURN_RADIUS = 0.65f;
constexpr float STRAIGHT_IN = 4.7f;
constexpr float STRAIGHT_OUT = 5.0f;
constexpr float TURN_LENGTH = PI * TURN_RADIUS * 0.5f;
constexpr float PATH_LENGTH = STRAIGHT_IN + TURN_LENGTH + STRAIGHT_OUT;
constexpr float BOX_SPEED = 0.9f;
float beltTime = 0.0f;
float previousFrameTime = 0.0f;
float cameraAngle = 0.65f;
float cameraDistance = 13.0f;
bool beltMoving = false;
bool perspectiveProjection = true;
bool resetRequested = false;

void InputProcess(GLFWwindow* window);
void DrawScene();

//--- 셰이더 파일 읽기, 컴파일, 프로그램 연결
// [20-02: 기존 셰이더 준비 - 14번과 같은 흐름] -> 맨 아래 같은 번호 설명 참고.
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

//--- 육면체의 여섯 면을 각각 삼각형 두 개로 구성한다.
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
        {-0.5f,-0.5f,-0.5f}, { 0.5f,-0.5f, 0.5f}, {-0.5f,-0.5f, 0.5f}
    };
    // [20-03: 흰색 정점과 물체별 색] -> 맨 아래 같은 번호 설명 참고.
    const GLfloat faceColors[6][3] = {
        {1, 1, 1}, {1, 1, 1}, {1, 1, 1},
        {1, 1, 1}, {1, 1, 1}, {1, 1, 1}
    };
    GLfloat colors[36][3];
    for (int i = 0; i < 36; ++i)
        for (int j = 0; j < 3; ++j)
            colors[i][j] = faceColors[i / 6][j];

    glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);
    glGenBuffers(2, vbo);

    //--- 위치와 색상을 각각의 VBO에 저장한다.
    glBindBuffer(GL_ARRAY_BUFFER, vbo[0]);
    glBufferData(GL_ARRAY_BUFFER, sizeof(positions), positions, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, nullptr);
    glEnableVertexAttribArray(0);

    glBindBuffer(GL_ARRAY_BUFFER, vbo[1]);
    glBufferData(GL_ARRAY_BUFFER, sizeof(colors), colors, GL_STATIC_DRAW);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 0, nullptr);
    glEnableVertexAttribArray(1);
}

// [20-04: 같은 큐브를 행렬과 색만 바꿔 재사용 / GLSL은 20-16] -> 맨 아래 같은 번호 설명 참고.
void DrawCube(const glm::mat4& model, const glm::vec3& color)
{
    glUniformMatrix4fv(glGetUniformLocation(shaderProgramID, "model"), 1, GL_FALSE, &model[0][0]);
    glUniform3fv(glGetUniformLocation(shaderProgramID, "objectColor"), 1, &color[0]);
    glDrawArrays(GL_TRIANGLES, 0, 36);
}

//--- 이동 거리 하나를 경로의 어느 구간에 놓을지 계산해서 위치와 진행 방향을 돌려준다.
// [20-05: 경로 거리에서 상자의 위치와 방향 구하기] -> 맨 아래 같은 번호 설명 참고.
void GetParcelPose(float distance, glm::vec3& position, float& yaw)
{
    distance = fmodf(distance, PATH_LENGTH);
    if (distance < 0.0f) distance += PATH_LENGTH;

    // [20-06: 첫 직선 - X 방향 이동] -> 맨 아래 같은 번호 설명 참고.
    if (distance < STRAIGHT_IN) {
        position = glm::vec3(-STRAIGHT_IN + distance, BELT_Y + 0.06f + BOX_SIZE * 0.5f, 0.0f);
        yaw = glm::radians(90.0f); //--- 첫 구간은 +X 방향으로 간다.
        return;
    }

    // [20-07: 코너 - 사분원 이동과 방향 회전] -> 맨 아래 같은 번호 설명 참고.
    distance -= STRAIGHT_IN;
    if (distance < TURN_LENGTH) {
        //--- 코너는 사분원으로 돌아서 상자가 위치와 방향을 자연스럽게 바꾼다.
        float t = distance / TURN_LENGTH;
        float angle = glm::radians(-90.0f + 90.0f * t);
        position = glm::vec3(TURN_RADIUS * cosf(angle), BELT_Y + 0.06f + BOX_SIZE * 0.5f,
            TURN_RADIUS + TURN_RADIUS * sinf(angle));
        yaw = -angle;
        return;
    }

    // [20-08: 두 번째 직선 - Z 방향 이동] -> 맨 아래 같은 번호 설명 참고.
    distance -= TURN_LENGTH;
    position = glm::vec3(TURN_RADIUS, BELT_Y + 0.06f + BOX_SIZE * 0.5f, TURN_RADIUS + distance);
    yaw = 0.0f; //--- 두 번째 구간은 +Z 방향으로 간다.
}

//--- 상자 앞면에 7세그먼트 숫자를 큐브 조각으로 그려서 번호를 알아볼 수 있게 한다.
// [20-09: 숫자 막대를 상자에 붙여 함께 움직이기] -> 맨 아래 같은 번호 설명 참고.
void DrawPackageNumber(const glm::mat4& boxRoot, int number)
{
    static const bool digits[5][7] = {
        { false, true, true, false, false, false, false },
        { true, true, false, true, true, false, true },
        { true, true, true, true, false, false, true },
        { false, true, true, false, false, true, true },
        { true, false, true, true, false, true, true }
    };
    const glm::vec3 ink(0.08f, 0.08f, 0.09f);
    const glm::vec2 centers[7] = {
        {0, 0.14f}, {0.10f, 0.07f}, {0.10f, -0.07f}, {0, -0.14f},
        {-0.10f, -0.07f}, {-0.10f, 0.07f}, {0, 0}
    };
    for (int segment = 0; segment < 7; ++segment) {
        if (!digits[number - 1][segment]) continue;
        bool horizontal = segment == 0 || segment == 3 || segment == 6;
        glm::mat4 mark = glm::translate(boxRoot,
            glm::vec3(centers[segment].x, centers[segment].y, BOX_SIZE * 0.5f + 0.008f));
        mark = glm::scale(mark, horizontal ? glm::vec3(0.19f, 0.035f, 0.018f)
            : glm::vec3(0.035f, 0.12f, 0.018f));
        DrawCube(mark, ink);
    }
}

// [20-10: 한번 누르는 키 명령] -> 맨 아래 같은 번호 설명 참고.
void KeyCallback(GLFWwindow* window, int key, int, int action, int mods)
{
    if (action != GLFW_PRESS) return;
    //--- 눌렀을 때 한 번만 바뀌는 명령은 콜백에서 처리한다.
    switch (key) {
    case GLFW_KEY_Q: case GLFW_KEY_ESCAPE:
        glfwSetWindowShouldClose(window, true); break;
    case GLFW_KEY_B:
        beltMoving = !beltMoving; break;
    case GLFW_KEY_P:
        perspectiveProjection = !perspectiveProjection; break;
    case GLFW_KEY_R:
        resetRequested = true; break;
    case GLFW_KEY_EQUAL:
    case GLFW_KEY_KP_ADD:
        if (key == GLFW_KEY_KP_ADD || (mods & GLFW_MOD_SHIFT)) cameraDistance = max(7.0f, cameraDistance - 1.0f);
        break;
    case GLFW_KEY_MINUS:
    case GLFW_KEY_KP_SUBTRACT:
        cameraDistance = min(24.0f, cameraDistance + 1.0f); break;
    }
}

void DrawScene()
{
    if (screenWidth <= 0 || screenHeight <= 0) return;
    glClearColor(0.79f, 0.86f, 0.90f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glUseProgram(shaderProgramID);
    glBindVertexArray(vao);

    //--- 카메라는 높이와 거리 값을 고정하고 y축 각도만 바꾸어 쿼터뷰를 유지한다.
    // [20-11: 회전하는 카메라와 두 종류 투영] -> 맨 아래 같은 번호 설명 참고.
    glm::vec3 cameraPosition(cameraDistance * 0.62f, cameraDistance * 0.72f,
        cameraDistance * 0.62f);
    glm::mat4 cameraRotation = glm::rotate(glm::mat4(1.0f), cameraAngle, glm::vec3(0, 1, 0));
    cameraPosition = glm::vec3(cameraRotation * glm::vec4(cameraPosition, 0.0f));
    glm::mat4 view = glm::lookAt(cameraPosition, glm::vec3(0.0f, 0.0f, 0.3f), glm::vec3(0, 1, 0));
    float aspect = float(screenWidth) / float(screenHeight);
    glm::mat4 projection;
    if (perspectiveProjection)
        projection = glm::perspective(glm::radians(45.0f), aspect, 0.1f, 100.0f);
    else {
        float halfHeight = cameraDistance * 0.48f;
        projection = glm::ortho(-halfHeight * aspect, halfHeight * aspect,
            -halfHeight, halfHeight, 0.1f, 100.0f);
    }
    glUniformMatrix4fv(glGetUniformLocation(shaderProgramID, "view"), 1, GL_FALSE, &view[0][0]);
    glUniformMatrix4fv(glGetUniformLocation(shaderProgramID, "projection"), 1, GL_FALSE, &projection[0][0]);

    //--- 바닥은 xz 평면에 놓고, 벨트는 그 위 일정한 높이에 세 구간으로 만든다.
    // [20-12: 큐브를 늘여 바닥과 벨트 만들기] -> 맨 아래 같은 번호 설명 참고.
    glm::mat4 floor = glm::translate(glm::mat4(1.0f), glm::vec3(0, -0.14f, 0.25f));
    floor = glm::scale(floor, glm::vec3(14.0f, 0.25f, 12.0f));
    DrawCube(floor, glm::vec3(0.40f, 0.46f, 0.48f));

    const glm::vec3 beltColor(0.12f, 0.15f, 0.17f);
    glm::mat4 firstBelt = glm::translate(glm::mat4(1.0f), glm::vec3(-2.5f, BELT_Y, 0));
    firstBelt = glm::scale(firstBelt, glm::vec3(5.0f, 0.12f, 1.3f));
    DrawCube(firstBelt, beltColor);
    glm::mat4 corner = glm::translate(glm::mat4(1.0f), glm::vec3(0.325f, BELT_Y, 0.325f));
    corner = glm::scale(corner, glm::vec3(1.3f, 0.12f, 1.3f));
    DrawCube(corner, beltColor);
    glm::mat4 secondBelt = glm::translate(glm::mat4(1.0f), glm::vec3(TURN_RADIUS, BELT_Y, 3.4f));
    secondBelt = glm::scale(secondBelt, glm::vec3(1.3f, 0.12f, 5.5f));
    DrawCube(secondBelt, beltColor);

    //--- 벨트 표면의 줄무늬도 얇은 큐브로 만들고, 시작할 때 벨트와 함께 흐르게 한다.
    // [20-12: 줄무늬를 옮겨 벨트가 흐르는 모습 만들기] -> 맨 아래 같은 번호 설명 참고.
    float stripeShift = beltMoving ? fmodf(beltTime * BOX_SPEED, 0.7f) : 0.0f;
    for (int i = 0; i < 8; ++i) {
        float x = -4.9f + fmodf(i * 0.7f + stripeShift, 4.9f);
        glm::mat4 stripe = glm::translate(glm::mat4(1.0f), glm::vec3(x, BELT_Y + 0.075f, 0));
        stripe = glm::scale(stripe, glm::vec3(0.075f, 0.035f, 1.18f));
        DrawCube(stripe, glm::vec3(0.72f, 0.75f, 0.73f));
    }
    for (int i = 0; i < 9; ++i) {
        float z = TURN_RADIUS + fmodf(i * 0.7f + stripeShift, 5.35f);
        glm::mat4 stripe = glm::translate(glm::mat4(1.0f), glm::vec3(TURN_RADIUS, BELT_Y + 0.075f, z));
        stripe = glm::scale(stripe, glm::vec3(1.18f, 0.035f, 0.075f));
        DrawCube(stripe, glm::vec3(0.72f, 0.75f, 0.73f));
    }

    //--- 다섯 상자의 경로 거리를 일정 간격으로 벌려서 순서가 유지되게 한다.
    // [20-13: 상자 5개의 거리 계산과 몸체/번호 그리기] -> 맨 아래 같은 번호 설명 참고.
    const glm::vec3 packageColors[5] = {
        {0.92f, 0.25f, 0.18f}, {0.95f, 0.66f, 0.12f}, {0.20f, 0.62f, 0.32f},
        {0.18f, 0.48f, 0.86f}, {0.68f, 0.30f, 0.78f}
    };
    for (int i = 0; i < 5; ++i) {
        float distance = beltMoving ? beltTime * BOX_SPEED + i * PATH_LENGTH / 5.0f
            : i * PATH_LENGTH / 5.0f;
        glm::vec3 position;
        float yaw = 0.0f;
        GetParcelPose(distance, position, yaw);
        glm::mat4 boxRoot = glm::translate(glm::mat4(1.0f), position);
        boxRoot = glm::rotate(boxRoot, yaw, glm::vec3(0, 1, 0));
        glm::mat4 box = glm::scale(boxRoot, glm::vec3(BOX_SIZE));
        DrawCube(box, packageColors[i]);
        DrawPackageNumber(boxRoot, i + 1);
    }
}

// [20-14: 매 프레임 시간 갱신과 카메라 입력, 리셋] -> 맨 아래 같은 번호 설명 참고.
void InputProcess(GLFWwindow* window)
{
    float now = float(glfwGetTime());
    float dt = previousFrameTime == 0.0f ? 0.0f : min(now - previousFrameTime, 0.05f);
    previousFrameTime = now;

    //--- 방향키는 누르고 있는 동안 카메라가 중심을 바라보며 좌우로 회전하게 한다.
    float turn = (glfwGetKey(window, GLFW_KEY_LEFT) == GLFW_PRESS ? 1.0f : 0.0f)
        - (glfwGetKey(window, GLFW_KEY_RIGHT) == GLFW_PRESS ? 1.0f : 0.0f);
    cameraAngle += turn * 0.9f * dt;
    if (beltMoving) beltTime += dt;

    // [20-14: 요청된 초기화를 실제 적용] -> 맨 아래 같은 번호 설명 참고.
    if (resetRequested) {
        //--- r을 누르면 벨트, 상자, 카메라를 처음 배치로 되돌린다.
        beltMoving = false;
        beltTime = 0.0f;
        cameraAngle = 0.65f;
        cameraDistance = 13.0f;
        perspectiveProjection = true;
        resetRequested = false;
    }
}

// [20-15: 초기화와 전체 실행 순서] -> 맨 아래 같은 번호 설명 참고.
int main()
{
    //--- GLFW, OpenGL 컨텍스트, GLEW 초기화
    if (!glfwInit()) return -1;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    GLFWwindow* window = glfwCreateWindow(WIDTH, HEIGHT, "work_20 - Parcel Logistics Center", nullptr, nullptr);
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
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glfwSwapInterval(1);
    glfwSetKeyCallback(window, KeyCallback);

    //--- 창 크기가 바뀌면 뷰포트와 투영에 사용할 크기를 갱신한다.
    glfwSetFramebufferSizeCallback(window, [](GLFWwindow*, int width, int height) {
        screenWidth = width;
        screenHeight = height;
        glViewport(0, 0, width, height);
    });
    glfwGetFramebufferSize(window, &screenWidth, &screenHeight);
    glViewport(0, 0, screenWidth, screenHeight);

    //--- 메인 루프
    // [20-15: 이벤트 -> 상태 갱신 -> 그리기 -> 표시] -> 맨 아래 같은 번호 설명 참고.
    while (!glfwWindowShouldClose(window)) {
        glfwPollEvents();
        InputProcess(window);
        DrawScene();
        glfwSwapBuffers(window);
    }
    glDeleteBuffers(2, vbo);
    glDeleteVertexArrays(1, &vao);
    glDeleteProgram(shaderProgramID);
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}


// ============================================================================
// [실습 20 오픈북 참고 노트 - 본문 번호와 연결해서 읽기]
// 사용법: 본문의 [20-XX: 이름]을 만나면 아래 같은 번호의 설명을 읽는다.
// Ctrl+F로 '20-07'처럼 번호를 검색하면 본문 표시와 아래 설명 사이를 오갈 수 있다.
// 아래 내용은 설명용 주석이다. 실행 코드를 추가하거나 동작을 고친 것이 아니다.
//
// 먼저 장면 이해: 바닥 위에 ㄱ자로 꺾이는 벨트가 있고, 번호 붙은 상자 5개가 이동.
// 바닥/벨트/줄무늬/상자/숫자 막대까지 모두 같은 기본 큐브를 늘이거나 줄여서 만든다.
// 14번에서 배운 VBO/VAO와 셰이더 초기화는 그대로 사용한다.
// 새 핵심은 '큐브 여러 번 그리기', '거리로 경로 위치 찾기', '숫자를 상자에 붙이기',
// '물체 대신 카메라를 회전시키기'다.
//
// 읽는 순서:
//   20-01 상태 -> 20-04 DrawCube -> 20-13 상자 배치 -> 20-05~08 경로 계산
//   -> 20-09 숫자 부착 -> 20-10/14 입력과 시간 -> 20-11 카메라 -> 20-12 벨트.
// 실행 순서:
//   main 초기화 -> 반복: PollEvents -> InputProcess -> DrawScene -> SwapBuffers.
// ============================================================================
//
// [20-01 설명: 장면의 규격과 현재 상태를 기억하는 변수]
// constexpr는 여기서 고정된 설정값이다. float/bool 상태는 실행 중 바뀐다.
// BELT_Y=.78: 벨트의 중심 높이. 윗면 높이 자체가 아니다.
// BOX_SIZE=.58: 원래 한 변 1인 큐브를 .58배 만들어 상자로 사용.
// TURN_RADIUS=.65: 상자 중심이 코너를 돌 때 그리는 원의 반지름.
// STRAIGHT_IN=4.7: 첫 직선 길이. STRAIGHT_OUT=5.0: 두 번째 직선 길이.
// TURN_LENGTH=PI*TURN_RADIUS*.5: 원 둘레 2*PI*r의 1/4, 즉 90도 코너 길이.
// PATH_LENGTH: 첫 직선 + 코너 + 두 번째 직선을 합친 이동 경로 길이(약 10.721).
// BOX_SPEED=.9: 초당 경로를 따라 .9 좌표 단위 이동.
// beltTime: 벨트가 움직이는 동안 쌓인 시간. 시간*속도=이동 거리.
// cameraAngle: 카메라의 Y축 회전각. 라디안 단위, 초기 .65.
// cameraDistance: 카메라 위치 크기와 직교 화면 범위를 조절하는 값, 초기 13.
//   실제 카메라 좌표 길이 자체는 아님: 위치에 .62/.72/.62를 곱해 만들기 때문.
// beltMoving: B로 변경. perspectiveProjection: P로 변경.
// resetRequested: R로 요청만 저장하고 InputProcess에서 실제 초기화한다.
//
// [20-02 설명: 14번에서 이미 배운 준비 과정]
// filetobuf는 GLSL 파일 읽기, MakeShader는 개별 컴파일, InitShader는 프로그램 링크.
// InitBuffer의 기본 큐브 좌표와 VAO/VBO 설정도 기존 방식이다.
// 위치 버퍼를 location 0(vPosition), 색 버퍼를 location 1(vColor)에 연결.
// 여기서는 큐브 36개 정점 항목만 저장한다. 사각뿔/축/구 데이터는 없다.
// 새 물체마다 정점 배열을 추가하는 대신 DrawCube를 여러 번 사용한다.
//
// [20-03 설명: 흰색 큐브 하나를 준비하는 이유]
// faceColors가 모두 (1,1,1)이다. 이것이 최종 물체가 모두 흰색이라는 뜻은 아니다.
// vertex.glsl에서 out_Color=vColor*objectColor로 색을 곱한다.
// 흰색(1,1,1)*빨강(1,0,0)=빨강. 따라서 objectColor만 바꾸어 물체별 색을 고른다.
// 14번의 정점별 무지개색 방식과 달리 이번 물체들은 기본적으로 물체별 단색이다.
// 조명/그림자 계산은 없다. 밝은색이라고 광원으로 작동하지 않는다.
//
// [20-04 설명: DrawCube는 직접 만든 '큐브 한 개 그리기' 함수]
// 인수 model: 이번 큐브의 크기/방향/위치. color: 이번 큐브의 색.
// 1) model uniform 전달. 2) objectColor uniform 전달. 3) 정점 36개 그리기.
// glDrawArrays(GL_TRIANGLES,0,36): 정점 36개를 3개씩 묶어 삼각형 12개.
// 함수 안에서 셰이더/VAO를 선택하지 않는다. DrawScene 앞부분에서 먼저 선택한다.
// 같은 VBO를 사용해도 model과 color가 다르면 바닥, 벨트, 상자, 숫자가 된다.
// 예: scale(14,.25,12)이면 넓고 얇은 바닥, scale(.58)이면 작은 정육면체 상자.
// model=T*S이면 정점에 크기부터 적용하고 마지막에 이동하므로 원하는 위치에 놓인다.
// 다른 물체용 model을 나중에 보내도 앞서 그리기 명령에 사용한 값은 소급 변경 안 됨.
//
// [20-05 설명: GetParcelPose - 이동 거리 하나를 위치와 방향으로 바꾸기]
// 이 함수가 이번 실습의 가장 중요한 추가 기능이다.
// distance=길의 시작점에서 몇 단위 갔는지. 좌표 X 자체가 아니다.
// position=그 거리에 해당하는 월드 위치. yaw=그 위치에서의 Y축 회전각.
// void인데 결과를 두 개 돌려주는 방법: position과 yaw를 & 참조로 받는다.
//   호출한 쪽의 변수를 직접 채우므로 함수 종료 뒤 두 값이 남아 있다.
//   GetParcelPose(distance,position,yaw); 이후 두 변수로 model을 만든다.
// distance는 값으로 받으므로 함수 안에서 빼도 호출한 쪽의 distance는 바뀌지 않는다.
//
// distance=fmodf(distance,PATH_LENGTH): 전체 길이를 넘으면 처음 범위로 되돌림.
// 예: 길이 10인 경로에서 거리 12는 경로 위 거리 2로 취급.
// 음수 나머지이면 PATH_LENGTH를 더해 0 이상 범위로 맞춘다.
// 중요한 실제 동작: 이 길은 ㄱ자이고 끝과 시작이 공간에서 연결되지 않는다.
// 따라서 끝에 도착한 상자는 시작으로 순간이동한다. 돌아오는 벨트는 구현하지 않았다.
//
// [20-06 설명: 첫 직선 - 왼쪽에서 오른쪽(+X)으로]
// distance<4.7이면 첫 구간.
// x=-4.7+distance, z=0.
//   거리 0: x=-4.7. 거리 2: x=-2.7. 거리 4.7에 접근: x=0에 접근.
// yaw=radians(90): 상자 앞면인 로컬 +Z를 진행 방향 +X로 돌려 놓는다.
// position.y=BELT_Y+.06+BOX_SIZE*.5 = .78+.06+.29 = 1.13.
//   벨트 두께 .12의 절반 .06으로 윗면 높이 계산,
//   그 위에 상자 높이 절반 .29를 더해야 상자 중심 높이가 된다.
//   상자 중심을 벨트 윗면에 놓으면 상자 절반이 벨트에 묻히기 때문.
// return은 이 구간 계산이 끝났으니 다른 구간을 계산하지 않고 나가라는 뜻.
//
// [20-07 설명: 코너 - 직선 방향을 부드럽게 바꾸는 1/4 원]
// 첫 구간을 지났으므로 distance-=STRAIGHT_IN으로 '코너 안에서 간 거리'만 남김.
// distance<TURN_LENGTH이면 코너 구간이다.
// t=distance/TURN_LENGTH: 코너를 얼마나 지났는지 0~1 비율.
// angle=radians(-90+90*t): 시작 -90도, 중간 -45도, 끝 0도.
// x=r*cos(angle), z=r+r*sin(angle), r=.65.
//   원의 중심은 XZ에서 (0,r), 반지름 r인 원의 일부를 사용한다.
// 시작 angle=-90: (x,z)=(0,0). 첫 직선의 끝과 일치.
// 끝 angle=0: (x,z)=(r,r). 다음 직선의 시작과 일치.
// 즉 좌표가 끊기지 않고 코너를 돈다. Y 높이는 계속 1.13으로 유지.
//
// 왜 distance를 angle로 바꾸나? 직선은 거리로 좌표를 구하지만 원은 각도가 필요해서.
// 호의 길이=반지름*각도(라디안). 같은 거리씩 진행하면 원에서도 같은 길이씩 진행.
// 따라서 이 방식은 직선에서 코너로 들어가도 경로상의 속력을 유지한다.
// yaw=-angle: 코너 시작 90도 -> 끝 0도로 상자의 방향도 함께 돌린다.
// 이것은 위치만 원 위로 옮기는 것에 더해, 번호 붙은 앞면이 진행 쪽을 보게 하는 처리.
// 위치만 바꾸고 yaw를 고정하면 옆으로 미끄러지듯 코너를 도는 모습이 된다.
//
// [20-08 설명: 두 번째 직선 - 뒤쪽(+Z)으로]
// 코너까지 지났으므로 distance-=TURN_LENGTH로 마지막 직선 안의 거리만 남김.
// x=TURN_RADIUS 고정, z=TURN_RADIUS+distance.
//   코너 끝 (.65,.65)에서 Z가 계속 증가, 최종 Z는 .65+5=5.65.
// yaw=0: 기본 큐브 앞면 +Z가 그대로 진행 방향.
// 경로 전체: (-4.7,0) -> (0,0) -> 1/4원 -> (.65,.65) -> (.65,5.65).
// 위 좌표쌍은 (X,Z)이고 Y는 동일하다.
//
// [20-09 설명: 숫자를 글꼴 대신 작은 막대 큐브들로 만든다]
// DrawPackageNumber(boxRoot,number)는 상자 앞면에 1~5를 그리는 사용자 함수.
// 전자시계 숫자처럼 막대 7개 중 필요한 것만 켠다.
// 막대 번호: 0=위, 1=오른쪽 위, 2=오른쪽 아래, 3=아래,
//            4=왼쪽 아래, 5=왼쪽 위, 6=가운데.
// digits[5][7]: 숫자별로 어떤 막대를 그릴지 true/false로 저장한 표.
// number=1이면 digits[0], number=5이면 digits[4]. 유효한 번호는 1~5다.
// false인 막대는 continue로 건너뛰고 true인 막대만 DrawCube로 그린다.
// centers는 상자 중심 기준의 각 막대 중심 X,Y 좌표다.
// horizontal은 0/3/6번 막대면 true. 가로막대는 넓고 낮게, 세로막대는 좁고 높게.
//
// 숫자가 상자와 함께 움직이고 도는 이유:
//   mark=translate(boxRoot,상자앞면에서의막대위치);
//   mark=scale(mark,막대크기);
// boxRoot=T(상자위치)*R(상자방향)이고 mark=boxRoot*T(막대위치)*S(막대크기).
// 정점 적용: 막대 크기 -> 상자 안의 위치 -> 상자와 같이 회전 -> 상자와 같이 이동.
// 독립된 I(단위행렬)에서 만들면 상자를 따라가지 않는다. boxRoot를 물려받는 게 핵심.
//
// 막대 Z=BOX_SIZE/2+.008: 로컬 앞면 +Z에서 살짝 바깥쪽에 둔다.
// 막대 두께 .018이므로 중심에서 앞뒤 .009. 현재 아주 일부는 표면 안쪽에 들어간다.
// boxRoot는 아직 상자 크기 scale 전이다. 막대 크기는 별도로 직접 정한다.
// 이미 scale된 box를 전달하면 위치/막대 크기까지 .58배가 되어 배치가 달라진다.
//
// [20-10 설명: 키 콜백 - 한번 누르는 명령]
// action!=GLFW_PRESS면 반환하므로 키 자동반복/떼짐은 무시.
// Q/ESC: 종료. B: beltMoving 반전. P: 원근/직교 반전.
// R: resetRequested=true만 저장. 실제 리셋은 20-14에서 수행.
// +: cameraDistance를 1 감소, 최소 7. 숫자패드 + 또는 Shift+=.
// -: cameraDistance를 1 증가, 최대 24. 숫자패드 - 또는 일반 -.
// +/-는 콜백 PRESS만 처리하므로 길게 누르면 계속 바뀌는 방식이 아니다.
// mods는 GLFW가 전달한 Shift 등 보조키 비트. 직접 초기값을 넣을 필요가 없다.
//
// [20-11 설명: 카메라와 투영 - 물체를 돌리는 대신 관찰 위치를 바꾼다]
// 카메라 기본 위치=(d*.62,d*.72,d*.62), d=cameraDistance.
// Y가 양수이므로 위에서 내려다보는 구도다.
// cameraRotation=Y축 회전(cameraAngle). 기본 위치 벡터를 이 행렬로 돌린다.
// vec4(cameraPosition,0)는 여기서 이동 성분을 받지 않는 벡터로 회전하겠다는 표현.
// 현재 회전행렬만 쓰므로 w=1이어도 XYZ 결과는 같지만 방향/오프셋 의미로 0을 사용.
// 회전은 월드 원점의 Y축 주위다. 바라보는 목표점은 (0,0,.3)으로 약간 다르다.
// view=lookAt(계산한카메라위치,목표점,월드위쪽Y).
// 좌우 방향키로 cameraAngle만 바꾸면 장면 자체는 그대로이고 보는 쪽이 달라진다.
// +/-는 d를 바꾸므로 카메라의 높이와 가로 거리 모두 바뀐다.
// 위의 '높이와 거리 고정' 주석은 각도만 바꾸는 동안의 의미로 읽어야 한다.
//
// perspective: 세로 시야각 45도, aspect=가로/세로, near=.1, far=100.
// 원근에서는 카메라가 가까워지면 물체가 크게 보인다.
// ortho: halfHeight=d*.48. Y범위 +-halfHeight, X범위 +-halfHeight*aspect.
// 직교는 카메라 거리만 바꿔서는 물체가 작아지지 않는다.
// 그래서 여기서는 d에 따라 투영 범위도 함께 바꿔 직교 모드에서도 줌 효과를 낸다.
// 창 전체 glViewport를 사용하고 projection에 aspect를 반영해 비율을 유지한다.
// 14번의 중앙 정사각형 뷰포트와 다른 방식이다.
// view/projection은 이 프레임 모든 물체가 공유. model/color만 물체마다 교체한다.
//
// [20-12 설명: 바닥, 벨트, 줄무늬 - 모두 늘인 큐브]
// 바닥: T(0,-.14,.25)*S(14,.25,12). 넓고 낮은 직육면체.
// 첫 벨트: T(-2.5,BELT_Y,0)*S(5,.12,1.3). X 방향으로 긴 직육면체.
// 코너: T(.325,BELT_Y,.325)*S(1.3,.12,1.3). 넓은 정사각형 판.
// 두 번째 벨트: T(.65,BELT_Y,3.4)*S(1.3,.12,5.5). Z 방향으로 긴 판.
// 코너 벨트 자체가 곡선 모양은 아니다. 상자 중심 경로만 1/4원으로 움직인다.
// 이 구조물의 정점은 매번 따로 만들지 않고 기본 큐브를 재사용한다.
//
// stripeShift=fmodf(beltTime*BOX_SPEED,.7): 줄무늬 이동량을 .7 간격으로 반복.
// 첫 벨트 줄은 얇은 X 두께, 긴 Z 폭. 두 번째 벨트 줄은 긴 X 폭, 얇은 Z 두께.
// fmodf로 직선 구간 범위를 넘은 줄을 반대쪽에 다시 나타나게 한다.
// 벨트 판 자체가 흐르는 것이 아니라 그 위 줄무늬 위치를 바꿔 움직이는 느낌을 만든다.
// 줄무늬는 직선 두 구간에만 있으며 코너를 연속해서 돌아가는 줄 경로는 없다.
// stripeShift 자체가 .7마다 되감기고 줄 개수/구간길이도 달라 완벽한 무봉제 운동은 아님.
// BELT_Y+.075 높이에 두께 .035인 줄을 놓으므로 벨트 표면보다 조금 튀어나온다.
// 상자 높이는 벨트 윗면 기준이라 이 줄과의 실제 접촉/충돌을 계산하는 코드는 없다.
//
// [20-13 설명: 상자 5개를 경로 위에 일정 간격으로 배치]
// i=0~4. 색은 packageColors[i], 번호는 i+1.
// 기본 간격=PATH_LENGTH/5. 상자 i의 시작 거리는 i*PATH_LENGTH/5.
// 움직일 때 distance=beltTime*BOX_SPEED + i*PATH_LENGTH/5.
// 다섯 상자 모두 같은 이동 거리를 더하므로 경로상의 간격이 유지된다.
// 직선거리(공간에서 두 중심 사이 거리)가 항상 같다는 뜻은 아니다. 특히 코너에서 다름.
// 상자끼리 충돌을 검사해서 간격을 유지하는 것이 아니라 같은 공식으로 유지하는 것이다.
//
// GetParcelPose가 position/yaw를 채운다 -> boxRoot=T(position)*Ry(yaw).
// box=boxRoot*S(BOX_SIZE) -> DrawCube로 상자 몸체 그리기.
// DrawPackageNumber(boxRoot,i+1) -> 같은 위치/방향을 공유하는 숫자 그리기.
// 회전 적용은 크기 -> 방향 회전 -> 이동 순서다.
// 상자 로컬 앞면(+Z)에 숫자를 만들었고 yaw가 이 앞면을 진행 방향으로 향하게 한다.
//
// 현재 B의 실제 동작 주의:
// distance=beltMoving ? 시간거리+시작거리 : 시작거리;
// 따라서 B로 끄면 '그 위치에서 정지'가 아니라 모든 상자가 처음 배치로 돌아간다.
// beltTime은 지우지 않고 멈춰 두므로 다시 B를 켜면 이전 진행 위치 근처로 돌아간다.
// 줄무늬도 끄면 stripeShift=0이 되어 기본 배치로 돌아간다.
// 진짜 일시정지가 목표라면 그리기에서 beltMoving 조건을 빼고 저장된 beltTime을
// 항상 사용하며, 시간 증가만 beltMoving으로 막는 구조가 필요하다(현재 코드는 그대로).
//
// [20-14 설명: 매 프레임 입력, 시간 갱신, 리셋]
// now=glfwGetTime(); 첫 프레임은 dt=0, 이후는 now-previousFrameTime.
// dt를 최대 .05초로 제한: 큰 멈춤 뒤 점프를 줄이지만 잘린 실제 시간은 버린다.
// turn=왼쪽눌림(1/0)-오른쪽눌림(1/0).
// cameraAngle += turn*.9*dt: 초당 .9라디안, 키를 누르는 동안 카메라 회전.
// if(beltMoving) beltTime+=dt: 정지 상태면 벨트 시간은 쌓이지 않는다.
//
// resetRequested가 true면:
//   이동 끄기, 벨트 시간=0, 카메라 각도=.65, 거리=13, 원근 투영=true.
//   마지막에 resetRequested=false로 요청을 소비해 다음 프레임에 반복 리셋하지 않음.
// 리셋이 함수 끝에 있어 같은 프레임 앞에서 변경한 카메라/시간도 초기값으로 덮는다.
//
// [20-15 설명: main에서 준비한 뒤 매 프레임 반복]
// 깊이 검사: 겹친 표면 중 깊이를 비교. 14번에도 있었음.
// GL_CULL_FACE/GL_BACK: 삼각형 감김 방향으로 뒷면 제거. 14번과 달리 켜져 있음.
// 깊이 검사와 뒷면 제거는 서로 다른 기능. 서로 가려지는 물체 처리는 깊이 검사가 담당.
// glfwSetKeyCallback: 처음 한번 함수 등록. GLFW가 이벤트 정보와 함께 나중에 호출.
// 창 크기 콜백: 실제 크기 저장 + 전체 뷰포트 설정. projection의 aspect도 새 값 사용.
// 반복: 이벤트 -> 현재 입력/시간/리셋 -> 장면 그리기 -> 화면 표시.
// B키 예: KeyCallback에서 beltMoving 변경 -> InputProcess가 시간 갱신
// -> DrawScene이 거리 계산 -> GetParcelPose가 위치/방향 계산 -> model 전달 -> 화면.
// 왼쪽키 예: InputProcess가 cameraAngle 증가 -> DrawScene의 카메라 위치 변화
// -> lookAt으로 view 변화 -> 모든 물체를 다른 방향에서 보게 됨.
//
// [20-16 설명: GLSL로 이어지는 길 - 실제 셰이더 두 파일 참고]
// C++ 위치 VBO -> location 0 -> vPosition. 색 VBO -> location 1 -> vColor.
// DrawScene이 view/projection 전달. DrawCube가 model/objectColor를 물체마다 전달.
// vertex.glsl: gl_Position=projection*view*model*vec4(vPosition,1.0);
//   물체 크기/방향/위치 -> 카메라 기준 -> 투영 순서. 결과는 아직 클립 좌표.
// OpenGL이 클리핑/w 나눗셈/뷰포트 변환을 거쳐 실제 화면 위치를 정한다.
// vertex.glsl: out_Color=vColor*objectColor; 흰 정점 색에 이번 물체 색을 곱함.
// fragment.glsl: FragColor=vec4(out_Color,1.0); 보간된 색에 알파 1을 붙여 출력.
// 깊이 검사 등을 통과한 색이 버퍼에 남고 SwapBuffers로 표시된다.
// 위치/카메라/숫자 부착 계산이 대부분 C++에 있어서 셰이더 자체는 여전히 짧다.
//
// [시험 빠른 수정표]
// 상자 속도: 20-01 BOX_SPEED. 멈춤 방식: 20-13 조건식 + 20-14 시간 증가.
// 상자 크기: BOX_SIZE. 상자 중심 높이/숫자 앞면 위치에도 이 값이 사용됨.
//   숫자 막대의 가로세로 크기는 고정값이라 상자를 크게 바꿀 때 따로 조절 필요.
// 상자 개수: 20-13 반복 횟수, 간격의 /5, 색 배열, 20-09 숫자표를 함께 수정.
// 코너 반지름/직선 길이: 20-01 + 20-05~08. 벨트 모형은 20-12의 별도 숫자도 확인.
//   경로 상수만 바꾸면 벨트 구조물 길이/위치가 자동으로 모두 맞춰지는 것은 아니다.
// 상자 번호 대신 장식 붙이기: 20-09의 boxRoot*T(local)*S(size) 구조 재사용.
// 카메라 회전 속도: 20-14의 .9. 줌 범위/단계: 20-10의 7/24/1.
// 직교 줌 정도: 20-11의 .48. 원근 시야각: 45도.
// 바닥/벨트 모양: 20-12의 translate/scale. 색: 각 DrawCube의 두 번째 인수.
// 초기 상태/리셋: 20-01 초기값과 20-14 리셋 값을 함께 확인.
// ============================================================================
