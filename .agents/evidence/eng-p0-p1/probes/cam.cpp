#include <Engine/Render2D/Camera2D.hpp>
#include <Engine/Scene/Scene.hpp>
#include <iostream>
int main(){
 Engine::Render2D::Camera2D c;c.SetZoom(2);auto v=c.WorldToScreen(c.GetPosition());std::cout<<v.x<<" "<<v.y<<"\n";
 Engine::Scene::EventBus bus;int n=0;
 bus.Subscribe<int>([i=0,&n](const int&)mutable{n=++i;});bus.Publish(1);bus.Publish(1);std::cout<<"calls="<<n<<"\n";
}
