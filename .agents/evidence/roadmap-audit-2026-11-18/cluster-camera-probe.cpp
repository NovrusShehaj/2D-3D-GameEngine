#include <Engine/Render3D/LightClusters.hpp>
#include <Engine/Render3D/Renderer3D.hpp>
#include <limits>
#include <iostream>
int main() {
    Engine::Render3D::Camera3D camera;
    camera.verticalFov = std::numeric_limits<float>::infinity();
    Engine::Render3D::Lighting lights;
    lights.points.push_back({{0,0,0},{1,1,1},10,1});
    try {
        const auto clusters = Engine::Render3D::BuildLightClusters(camera, lights);
        std::cout << "invalid infinite FOV accepted; clusters=" << clusters.ClusterCount() << '\n';
    } catch (const std::invalid_argument &error) {
        std::cout << "rejected: " << error.what() << '\n';
    }
}
