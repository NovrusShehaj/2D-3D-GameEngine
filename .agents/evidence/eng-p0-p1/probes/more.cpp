#include <Engine/Animation/SpriteAnimation.hpp>
#include <Engine/Assets/AssetManager.hpp>
#include <Engine/Physics2D/World.hpp>
#include <Engine/Scene/SceneSerializer.hpp>
#include <iostream>
using namespace Engine;
int main(){
 Physics2D::World w; auto a=w.Add({{0,-20,10,10}}); w.Add({{0,0.1f,100,10}});
 w.Move(a,{0,20}); try{w.Move(a,{1,0});}catch(std::exception&e){std::cout<<e.what()<<"\n";}
 Physics2D::World q; auto m=q.Add({{0,0,10,10}}); Physics2D::Collider b{{20,20,10,10}}; b.oneWay=true;q.Add(b);std::cout<<"dx="<<q.Move(m,{20,30}).displacement.x<<"\n";
 Animation::AnimationClip clip{"c",{{{},1},{{},1}},true};
 Animation::AnimationStateMachine f;f.Start(f.AddState("s",clip));auto g=f;
 std::cout<<"clip alias="<<(f.GetAnimator().GetClip()==g.GetAnimator().GetClip())<<"\n";
 Animation::SpriteAnimator x;x.Play(&clip);x.Update(1);x.Update(10);std::cout<<"frame="<<x.GetFrameIndex()<<"\n";
 Assets::AssetManager am(nullptr,"main");auto h=am.Load<Assets::TextAsset>("README.md"); am.Shutdown();am.Load<Assets::TextAsset>("LICENSE");std::cout<<"old alias="<<(am.Get(h)!=nullptr)<<"\n";
 Scene::Scene s;s.CreateEntity();std::string json,err; Scene::SceneSerializer::Save(s,json,err);std::cout<<"round="<<Scene::SceneSerializer::Load(json,s,err)<<" count="<<s.GetEntityCount()<<"\n";
}
