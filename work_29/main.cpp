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
#include <random>

#define WIDTH 1920
#define HEIGHT 1080

using namespace std;

GLuint shaderProgramID = 0;
GLuint vao = 0, vbo[3] = {};
int screenWidth = WIDTH, screenHeight = HEIGHT;

void InputProcess(GLFWwindow* window);
void DrawScene();
void KeyCallback(GLFWwindow* window, int key, int scancode, int action, int mods);
void UpdateAnimation(float deltaTime);

constexpr float PI = 3.1415926535f;
constexpr int CUBE_COUNT = 36, PYRAMID_COUNT = 18, GROUND_COUNT = 6;
constexpr int PYRAMID_FIRST = CUBE_COUNT;
constexpr int GROUND_FIRST = PYRAMID_FIRST + PYRAMID_COUNT;
constexpr int CIRCLE_FIRST = GROUND_FIRST + GROUND_COUNT;
constexpr int CIRCLE_SEGMENTS = 128;
constexpr int SPHERE_FIRST = CIRCLE_FIRST + CIRCLE_SEGMENTS;
constexpr int SPHERE_STACKS = 20, SPHERE_SLICES = 32;
constexpr int SPHERE_COUNT = SPHERE_STACKS * SPHERE_SLICES * 6;
constexpr float GROUND_Y = -0.55f, GROUND_SIZE = 4.2f;
const glm::vec3 cameraPos(3.0f, 2.0f, 5.0f);
const glm::vec3 lightColor(1.0f);
float lightAngle = 85.0f;
float lightRadius = 2.25f;
float lightIntensity = 1.0f;
bool lightRotating = false;

struct Planet {
    glm::vec3 color;
    float size, radius, tilt, heading, angle, angularSpeed;
};

//--- 수성, 금성, 지구의 크기와 궤도 반지름, 기울기, 공전 속도를 각각 지정한다.
Planet planets[] = {
    {{0.95f, 0.10f, 0.08f}, 0.14f, 1.02f, 48.0f,   0.0f,  65.0f, 75.0f},
    {{0.12f, 0.82f, 0.15f}, 0.20f, 1.28f, 54.0f,  44.0f, 160.0f, 55.0f},
    {{0.12f, 0.26f, 1.00f}, 0.26f, 1.57f, 46.0f, -52.0f, 245.0f, 38.0f}
};

struct Snowflake {
    glm::vec3 position;
    float size, fallSpeed;
};

Snowflake snowflakes[160] = {};
bool snowStarted = false;
bool snowFalling = false;

/*
Planet                      행성 하나의 정보
├── color                   행성의 RGB 재질색
├── size                    행성 자체의 반지름
├── radius                  공전 궤도의 반지름
├── tilt                    X축 기준 궤도면의 기울기
├── heading                 Y축 기준 궤도면이 향하는 방향
├── angle                   궤도 위에서 행성이 현재 있는 각도
└── angularSpeed            1초에 공전하는 각도

Snowflake                   눈송이 하나의 정보
├── position                월드 좌표 (x, y, z)
├── size                    눈송이 육면체의 한 변 길이
└── fallSpeed               1초에 내려가는 거리
*/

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

//--- work_26의 육면체와 사각뿔 정점에 바닥, 궤도, 구 정점을 이어 붙인다.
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
        //--- 사각뿔은 바닥 모서리 두 점과 꼭대기를 연결해서 옆면을 만든다.
        {-0.5f,-0.5f, 0.5f}, { 0.5f,-0.5f, 0.5f}, {0.0f,0.5f,0.0f},
        { 0.5f,-0.5f,-0.5f}, {-0.5f,-0.5f,-0.5f}, {0.0f,0.5f,0.0f},
        {-0.5f,-0.5f,-0.5f}, {-0.5f,-0.5f, 0.5f}, {0.0f,0.5f,0.0f},
        { 0.5f,-0.5f, 0.5f}, { 0.5f,-0.5f,-0.5f}, {0.0f,0.5f,0.0f},
        //--- 사각뿔 바닥은 사각형이므로 삼각형 두 개가 필요하다.
        {-0.5f,-0.5f,-0.5f}, { 0.5f,-0.5f,-0.5f}, { 0.5f,-0.5f, 0.5f},
        {-0.5f,-0.5f,-0.5f}, { 0.5f,-0.5f, 0.5f}, {-0.5f,-0.5f, 0.5f},
        //--- XZ 평면에 바닥을 만들고 법선이 +Y를 향하도록 정점을 배치한다.
        {-0.5f,0.0f, 0.5f}, { 0.5f,0.0f, 0.5f}, { 0.5f,0.0f,-0.5f},
        {-0.5f,0.0f, 0.5f}, { 0.5f,0.0f,-0.5f}, {-0.5f,0.0f,-0.5f}
    };
    constexpr int vertexCount = SPHERE_FIRST + SPHERE_COUNT;
    GLfloat allPositions[vertexCount][3] = {};
    GLfloat colors[vertexCount][3] = {};
    GLfloat normals[vertexCount][3] = {};
    for (int i = 0; i < CIRCLE_FIRST; ++i)
        for (int j = 0; j < 3; ++j) {
            allPositions[i][j] = positions[i][j];
            colors[i][j] = 1.0f; // 도형의 재질색은 objectColor uniform으로 설정
        }

    //--- 각 삼각형의 두 변을 외적하면 면에 수직인 법선이 나온다.
    //--- 같은 면의 정점에는 같은 법선을 넣어 평평한 면과 모서리를 유지한다.
    for (int i = 0; i < CIRCLE_FIRST; i += 3) {
        glm::vec3 a(positions[i][0], positions[i][1], positions[i][2]);
        glm::vec3 b(positions[i+1][0], positions[i+1][1], positions[i+1][2]);
        glm::vec3 c(positions[i+2][0], positions[i+2][1], positions[i+2][2]);
        glm::vec3 normal = glm::normalize(glm::cross(b - a, c - a));
        for (int vertex = 0; vertex < 3; ++vertex)
            for (int j = 0; j < 3; ++j)
                normals[i + vertex][j] = normal[j];
    }
    //--- 반지름 1인 원을 저장하고 DrawScene에서 행성별 크기와 기울기를 적용한다.
    for (int i = 0; i < CIRCLE_SEGMENTS; ++i) {
        float angle = 2.0f * PI * float(i) / CIRCLE_SEGMENTS;
        allPositions[CIRCLE_FIRST + i][0] = sinf(angle);
        allPositions[CIRCLE_FIRST + i][2] = cosf(angle);
        for (int j = 0; j < 3; ++j)
            colors[CIRCLE_FIRST + i][j] = 1.0f;
    }

    //--- work_27과 같은 위도/경도 방식으로 단위 구와 부드러운 법선을 만든다.
    int index = SPHERE_FIRST;
    auto point = [](float phi, float theta) {
        return glm::vec3(cosf(phi) * cosf(theta), sinf(phi), cosf(phi) * sinf(theta));
    };
    for (int stack = 0; stack < SPHERE_STACKS; ++stack) {
        float phi0 = -PI * 0.5f + PI * float(stack) / SPHERE_STACKS;
        float phi1 = -PI * 0.5f + PI * float(stack + 1) / SPHERE_STACKS;
        for (int slice = 0; slice < SPHERE_SLICES; ++slice) {
            float theta0 = 2.0f * PI * float(slice) / SPHERE_SLICES;
            float theta1 = 2.0f * PI * float(slice + 1) / SPHERE_SLICES;
            glm::vec3 p00 = point(phi0, theta0), p01 = point(phi0, theta1);
            glm::vec3 p10 = point(phi1, theta0), p11 = point(phi1, theta1);
            const glm::vec3 triangles[] = {p00, p10, p11, p00, p11, p01};
            for (const glm::vec3& position : triangles) {
                for (int j = 0; j < 3; ++j) {
                    allPositions[index][j] = position[j];
                    colors[index][j] = 1.0f;
                    normals[index][j] = position[j];
                }
                ++index;
            }
        }
    }

    glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);
    glGenBuffers(3, vbo);

    //--- work_26의 위치(0), 색상(1), 법선(2) VBO를 그대로 사용한다.
    glBindBuffer(GL_ARRAY_BUFFER, vbo[0]);
    glBufferData(GL_ARRAY_BUFFER, sizeof(allPositions), allPositions, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, nullptr);
    glEnableVertexAttribArray(0);

    glBindBuffer(GL_ARRAY_BUFFER, vbo[1]);
    glBufferData(GL_ARRAY_BUFFER, sizeof(colors), colors, GL_STATIC_DRAW);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 0, nullptr);
    glEnableVertexAttribArray(1);

    glBindBuffer(GL_ARRAY_BUFFER, vbo[2]);
    glBufferData(GL_ARRAY_BUFFER, sizeof(normals), normals, GL_STATIC_DRAW);
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, 0, nullptr);
    glEnableVertexAttribArray(2);
}

void DrawScene()
{
    if (screenWidth <= 0 || screenHeight <= 0) return;
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glUseProgram(shaderProgramID);
    int side = min(screenWidth, screenHeight);
    glViewport((screenWidth - side) / 2, (screenHeight - side) / 2, side, side);
    glm::mat4 view = glm::lookAt(cameraPos, glm::vec3(0.0f), glm::vec3(0, 1, 0));
    glm::mat4 projection = glm::ortho(-3.4f, 3.4f, -3.4f, 3.4f, 0.1f, 20.0f);
    GLint modelLoc = glGetUniformLocation(shaderProgramID, "model");
    GLint viewLoc = glGetUniformLocation(shaderProgramID, "view");
    GLint projLoc = glGetUniformLocation(shaderProgramID, "projection");
    GLint colorLoc = glGetUniformLocation(shaderProgramID, "objectColor");
    GLint lightingLoc = glGetUniformLocation(shaderProgramID, "lightingEnabled");
    glUniformMatrix4fv(viewLoc, 1, GL_FALSE, &view[0][0]);
    glUniformMatrix4fv(projLoc, 1, GL_FALSE, &projection[0][0]);
    glBindVertexArray(vao);
    glEnable(GL_DEPTH_TEST);

    //--- 광원의 높이도 반지름에 비례하므로 n/f로 원점을 향해 가까워지거나 멀어진다.
    float radians = glm::radians(lightAngle);
    glm::vec3 lightPos = lightRadius * glm::vec3(sinf(radians), 0.77f, cosf(radians));
    glUniform3fv(glGetUniformLocation(shaderProgramID, "lightPos"), 1, &lightPos[0]);
    glUniform3fv(glGetUniformLocation(shaderProgramID, "lightColor"), 1, &lightColor[0]);
    glUniform1f(glGetUniformLocation(shaderProgramID, "lightIntensity"), lightIntensity);
    glUniform3fv(glGetUniformLocation(shaderProgramID, "viewPos"), 1, &cameraPos[0]);

    //--- 바닥과 피라미드에 work_26과 같은 Phong 조명을 적용한다.
    glUniform1i(lightingLoc, true);
    glUniform3f(colorLoc, 0.48f, 0.48f, 0.48f);
    glm::mat4 model = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, GROUND_Y, 0.0f));
    model = glm::scale(model, glm::vec3(GROUND_SIZE, 1.0f, GROUND_SIZE));
    glUniformMatrix4fv(modelLoc, 1, GL_FALSE, &model[0][0]);
    glDrawArrays(GL_TRIANGLES, GROUND_FIRST, GROUND_COUNT);

    model = glm::scale(glm::mat4(1.0f), glm::vec3(1.1f));
    glUniformMatrix4fv(modelLoc, 1, GL_FALSE, &model[0][0]);
    glUniform3f(colorLoc, 0.06f, 0.83f, 0.92f);
    glDrawArrays(GL_TRIANGLES, PYRAMID_FIRST, PYRAMID_COUNT);

    for (const Planet& planet : planets) {
        //--- 궤도와 행성 위치에 같은 변환을 적용해 행성이 궤도선을 따라 움직인다.
        glm::mat4 orbit = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.88f, 0.0f));
        orbit = glm::rotate(orbit, glm::radians(planet.heading), glm::vec3(0, 1, 0));
        orbit = glm::rotate(orbit, glm::radians(planet.tilt), glm::vec3(1, 0, 0));
        model = glm::scale(orbit, glm::vec3(planet.radius));
        glUniformMatrix4fv(modelLoc, 1, GL_FALSE, &model[0][0]);
        glm::vec3 orbitColor = planet.color * 0.28f;
        glUniform3fv(colorLoc, 1, &orbitColor[0]);
        glUniform1i(lightingLoc, false);
        glDrawArrays(GL_LINE_LOOP, CIRCLE_FIRST, CIRCLE_SEGMENTS);

        float angle = glm::radians(planet.angle);
        glm::vec3 position(model * glm::vec4(sinf(angle), 0.0f, cosf(angle), 1.0f));
        model = glm::translate(glm::mat4(1.0f), position);
        model = glm::scale(model, glm::vec3(planet.size));
        glUniformMatrix4fv(modelLoc, 1, GL_FALSE, &model[0][0]);
        glUniform3fv(colorLoc, 1, &planet.color[0]);
        glUniform1i(lightingLoc, true);
        glDrawArrays(GL_TRIANGLES, SPHERE_FIRST, SPHERE_COUNT);
    }

    //--- 광원과 눈송이는 같은 육면체 정점을 사용한다.
    glUniform1i(lightingLoc, false);
    glUniform3fv(colorLoc, 1, &lightColor[0]);
    model = glm::translate(glm::mat4(1.0f), lightPos);
    model = glm::scale(model, glm::vec3(0.18f));
    glUniformMatrix4fv(modelLoc, 1, GL_FALSE, &model[0][0]);
    glDrawArrays(GL_TRIANGLES, 0, CUBE_COUNT);

    if (snowStarted) {
        glUniform1i(lightingLoc, true);
        for (const Snowflake& snowflake : snowflakes) {
            model = glm::translate(glm::mat4(1.0f), snowflake.position);
            model = glm::scale(model, glm::vec3(snowflake.size));
            glUniformMatrix4fv(modelLoc, 1, GL_FALSE, &model[0][0]);
            glDrawArrays(GL_TRIANGLES, 0, CUBE_COUNT);
        }
    }
}

float RandomRange(float low, float high)
{
    static mt19937 engine(random_device{}());
    return uniform_real_distribution<float>(low, high)(engine);
}

void ResetSnowflake(Snowflake& snowflake)
{
    snowflake.size = RandomRange(0.022f, 0.050f);
    snowflake.fallSpeed = RandomRange(0.55f, 1.65f);
    float extent = (GROUND_SIZE - snowflake.size) * 0.5f;
    snowflake.position = glm::vec3(RandomRange(-extent, extent), RandomRange(2.35f, 2.55f),
                                  RandomRange(-extent, extent));
}

void KeyCallback(GLFWwindow* window, int key, int, int action, int)
{
    if (action != GLFW_PRESS && action != GLFW_REPEAT) return;
    switch (key) {
    case GLFW_KEY_S:
        if (action != GLFW_PRESS) break;
        if (!snowStarted) {
            for (Snowflake& snowflake : snowflakes) {
                ResetSnowflake(snowflake);
                //--- 처음에는 눈송이가 위에서 서로 다른 시점에 들어오게 한다.
                snowflake.position.y += RandomRange(0.0f, 2.0f);
            }
            snowStarted = true;
        }
        snowFalling = !snowFalling;
        break;
    case GLFW_KEY_R:
        if (action == GLFW_PRESS) lightRotating = !lightRotating;
        break;
    case GLFW_KEY_N: lightRadius = max(lightRadius - 0.15f, 1.3f); break;
    case GLFW_KEY_F: lightRadius = min(lightRadius + 0.15f, 3.2f); break;
    case GLFW_KEY_EQUAL:
    case GLFW_KEY_KP_ADD:
        lightIntensity = min(lightIntensity + 0.1f, 2.0f);
        break;
    case GLFW_KEY_MINUS:
    case GLFW_KEY_KP_SUBTRACT:
        lightIntensity = max(lightIntensity - 0.1f, 0.0f);
        break;
    case GLFW_KEY_Q: glfwSetWindowShouldClose(window, true); break;
    }
}

void InputProcess(GLFWwindow* window)
{
    if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
        glfwSetWindowShouldClose(window, true);
}

void UpdateAnimation(float dt)
{
    for (Planet& planet : planets)
        planet.angle = fmod(planet.angle + planet.angularSpeed * dt, 360.0f);
    if (lightRotating)
        lightAngle = fmod(lightAngle + 45.0f * dt, 360.0f);
    if (snowFalling) {
        for (Snowflake& snowflake : snowflakes) {
            snowflake.position.y -= snowflake.fallSpeed * dt;
            if (snowflake.position.y - snowflake.size * 0.5f <= GROUND_Y)
                ResetSnowflake(snowflake);
        }
    }
}

int main()
{
    //--- GLFW, OpenGL 컨텍스트, GLEW 초기화
    if (!glfwInit()) return -1;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    GLFWwindow* window = glfwCreateWindow(WIDTH, HEIGHT, "work_29 - Snowfall", nullptr, nullptr);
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
    cout << "S: snowfall start/pause | R: light orbit start/stop\n"
            "N / F: light closer/farther | + / -: brighter/dimmer | Q / Esc: exit\n";

    //--- 창 크기가 바뀌면 뷰포트와 투영에 사용할 크기를 갱신한다.
    glfwSetFramebufferSizeCallback(window, [](GLFWwindow*, int width, int height) {
        screenWidth = width;
        screenHeight = height;
        glViewport(0, 0, width, height);
    });
    glfwGetFramebufferSize(window, &screenWidth, &screenHeight);
    glViewport(0, 0, screenWidth, screenHeight);

    //--- 메인 루프
    double previousTime = glfwGetTime();
    while (!glfwWindowShouldClose(window)) {
        double currentTime = glfwGetTime();
        //--- 창을 끌거나 중단했다 돌아왔을 때 한 번에 멀리 움직이지 않도록 제한한다.
        float deltaTime = min(float(currentTime - previousTime), 0.05f);
        previousTime = currentTime;
        glfwPollEvents();
        InputProcess(window);
        UpdateAnimation(deltaTime);
        DrawScene();
        glfwSwapBuffers(window);
    }
    glDeleteBuffers(3, vbo);
    glDeleteVertexArrays(1, &vao);
    glDeleteProgram(shaderProgramID);
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
