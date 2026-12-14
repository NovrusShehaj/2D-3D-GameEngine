#include <Engine/Scene/SceneSerializer.hpp>
#include <Engine/Gameplay/SaveGame.hpp>
#include "Engine/Testing/TestSeams.hpp"
#include <fstream>
#include <iostream>
int main(){
 Engine::Scene::Scene s; auto old=s.CreateEntity(); s.Clear(); auto next=s.CreateEntity();
 std::cout<<"alias="<<(old==next)<<" live="<<s.IsAlive(old)<<"\n";
 std::string err;
 std::cout<<"bad scene accepted="<< Engine::Scene::SceneSerializer::Load(R"({"format":"GameEngine.Scene","version":1,"entities":false})",s,err)<<" count="<<s.GetEntityCount()<<"\n";
 using namespace Engine::Gameplay;
 SaveData a,b; a.SetInt("n",1); b.SetInt("n",2);
 auto p="slot.json"; std::cout<<SaveFile::Write(p,a,err)<<SaveFile::Write(p,b,err);
 std::ofstream(p)<<"broken";
 SaveData c; std::cout<<" recovery="<<SaveFile::Read(p,c).fromBackup;
 Engine::Testing::FailNextAtomicWrite(1,true);
 std::cout<<" write="<<SaveFile::Write(p,c,err)<<" recoverable="<<SaveFile::Read(p,c).Ok()<<"\n";
}
