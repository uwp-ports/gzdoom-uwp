// Basic launcher with gamepad nav
#include <SDL.h>
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
#include "imgui.h"
#include "imgui_impl_sdl2.h"
#include "imgui_impl_opengl3.h"
#include "m_argv.h"

namespace fs = std::filesystem;
using List = std::vector<std::string>;

static std::string Lower(std::string s)
{
	for (auto &c : s) c = (char)std::tolower((unsigned char)c);
	return s;
}

static void Scan(const std::string &root, List &iwads, List &mods)
{
	std::error_code ec;
	fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end;
	for (; !ec && it != end; it.increment(ec))
	{
		std::string path, name, ext;
		try
		{
			path = it->path().string();
			name = Lower(it->path().filename().string());
			ext = Lower(it->path().extension().string());
		}
		catch (...) { continue; }

		if (name == "gzdoom.pk3" || name == "game_support.pk3" || name == "brightmaps.pk3" ||
			name == "lights.pk3" || name == "game_widescreen_gfx.pk3") continue;

		if (ext == ".ipk3" || ext == ".iwad") iwads.push_back(path);
		else if (ext == ".wad")
		{
			char magic[4] = {};
			std::ifstream(it->path(), std::ios::binary).read(magic, 4);
			(std::string(magic, 4) == "IWAD" ? iwads : mods).push_back(path);
		}
		else if (ext == ".pk3" || ext == ".pk7" || ext == ".deh" || ext == ".bex") mods.push_back(path);
	}
	std::sort(iwads.begin(), iwads.end());
	std::sort(mods.begin(), mods.end());
}

void RunLauncher(const char *dataDir, FArgs *args)
{
	// Respect an explicit command line.
	if (args->CheckParm("-iwad")) return;

	const std::string root = dataDir, saveFile = root + "launcher_last.txt";
	List iwads, mods, picked; // picked is in load order
	Scan(root, iwads, mods);

	std::string iwad, line;
	std::ifstream in(saveFile);
	std::getline(in, iwad);
	while (std::getline(in, line))
		if (std::find(mods.begin(), mods.end(), line) != mods.end()) picked.push_back(line);
	in.close();
	if (std::find(iwads.begin(), iwads.end(), iwad) == iwads.end())
		iwad = iwads.empty() ? "" : iwads[0];

	if (SDL_InitSubSystem(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) < 0) return;
	SDL_Window *win = SDL_CreateWindow("Launcher", 0, 0, 0, 0, SDL_WINDOW_FULLSCREEN_DESKTOP | SDL_WINDOW_OPENGL);
	SDL_GLContext gl_context = SDL_GL_CreateContext(win);
	SDL_GL_MakeCurrent(win, gl_context);
	SDL_GL_SetSwapInterval(1); // Enable vsync

	ImGui::CreateContext();
	ImGuiIO &io = ImGui::GetIO();
	io.IniFilename = nullptr;
	io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;

	ImGui_ImplSDL2_InitForOpenGL(win, gl_context);
	ImGui_ImplOpenGL3_Init("#version 130");

	auto label = [&](const std::string &p) { return p.substr(std::min(root.size(), p.size())); };
	bool launch = false, first = true;

	while (!launch)
	{
		SDL_Event e;
		while (SDL_PollEvent(&e))
		{
			ImGui_ImplSDL2_ProcessEvent(&e);
			if (e.type == SDL_QUIT) exit(0);
		}
		ImGui_ImplOpenGL3_NewFrame();
		ImGui_ImplSDL2_NewFrame();
		ImGui::NewFrame();

		const ImVec2 size = io.DisplaySize;
		io.FontGlobalScale = size.y / 540.0f;
		// inset 5% for TV overscan
		ImGui::SetNextWindowPos(ImVec2(size.x * .05f, size.y * .05f));
		ImGui::SetNextWindowSize(ImVec2(size.x * .9f, size.y * .9f));
		ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
		ImGui::Begin("GZDoom", nullptr, ImGuiWindowFlags_NoDecoration);
		ImGui::PopStyleVar();
		ImGui::TextUnformatted("GZDoom 4.14.2    Start: Launch current config   Y: Clear selected mods");

		const float h = -ImGui::GetFrameHeightWithSpacing();
		ImGui::BeginChild("iwads", ImVec2(size.x * .3f, 0), ImGuiChildFlags_Borders | ImGuiChildFlags_NavFlattened);
		ImGui::TextUnformatted("Game");
		for (auto &p : iwads)
		{
			if (ImGui::Selectable(label(p).c_str(), p == iwad)) iwad = p;
			if (first && p == iwad) ImGui::SetItemDefaultFocus();
		}
		ImGui::EndChild();
		ImGui::SameLine();

		ImGui::BeginChild("mods", ImVec2(0, 0), ImGuiChildFlags_Borders | ImGuiChildFlags_NavFlattened);
		ImGui::TextUnformatted("Mods");
		for (auto &p : mods)
		{
			auto at = std::find(picked.begin(), picked.end(), p);
			const bool on = at != picked.end();
			std::string text = (on ? "[" + std::to_string(at - picked.begin() + 1) + "] " : "[ ] ")
				+ label(p) + "###" + p;
			if (ImGui::Selectable(text.c_str(), on))
			{
				if (on) picked.erase(at);
				else picked.push_back(p);
			}
		}
		ImGui::EndChild();

		if (iwads.empty()) ImGui::Text("No IWADs found in %s", root.c_str());
		else if (ImGui::IsKeyPressed(ImGuiKey_GamepadStart, false)) launch = true;
		else if (ImGui::IsKeyPressed(ImGuiKey_GamepadFaceUp, false)) picked.clear();
		ImGui::End();
		first = false;

		// todo: may need a clear
		ImGui::Render();
		ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
		SDL_GL_SwapWindow(win);
	}

	std::ofstream out(saveFile, std::ios::trunc);
	out << iwad << '\n';
	for (auto &p : picked) out << p << '\n';

	args->AppendArg("-iwad");
	args->AppendArg(iwad.c_str());
	if (!picked.empty()) args->AppendArg("-file");
	for (auto &p : picked) args->AppendArg(p.c_str());

	// Release everything so the engine can create its own window.
	ImGui_ImplOpenGL3_Shutdown();
	ImGui_ImplSDL2_Shutdown();
	ImGui::DestroyContext();
	SDL_GL_DeleteContext(gl_context);
	SDL_DestroyWindow(win);
	SDL_QuitSubSystem(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER);
}
