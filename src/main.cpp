#include "game.hh"
#include "madnight.hh"
#include "book_scene.hh"
#include "fonts.hh"
#include "title_scene.hh"
#include "voice_lines.hh"

#include <EASTL/vector.h>
#include <psyqo/coroutine.hh>

// the image a PCDRV build reads off the host, see tools/make_assets.sh
const char* g_gameIsoName = "dialtone.bin";

class DialtoneGame final : public MadnightEngineGame {
  public:
	psyqo::Coroutine<> InitialLoad(void) override;
};

static DialtoneGame s_game;
VoiceLines g_voiceLines;
MadnightEngineGame& g_madnightEngineGame = s_game;

psyqo::Coroutine<> DialtoneGame::InitialLoad(void) {
	// built here, not as a global: the Camera inside needs the engine's trig tables
	static BookScene bookScene;
	static TitleScene titleScene(&bookScene);
	static constexpr const char* meshes[] = {"DESK",	"PHONE",   "MUG",		"HANDSET", "LAMP",		 "LAMPLIT", "KEY",
											 "KEYSEL", "KEYLIT", "LINEBOARD", "BOOK",	   "BOOKDONE", "AUTOBOX"};
	eastl::vector<LoadQueue> files;
	for (auto mesh : meshes) {
		LoadQueue entry;
		entry.name.sprintf("MODELS/%s.MB", mesh);
		entry.type = LoadFileType::OBJECT;
		files.push_back(entry);
	}
	fonts::Queue(files);
	co_await g_madnightEngine.HardLoadingScreen(eastl::move(files), &titleScene);
	// the optional voice pack loads behind the title screen, after the loader has had sound RAM to itself
	co_await g_voiceLines.Load();
}

int main() { return g_madnightEngine.run(); }
