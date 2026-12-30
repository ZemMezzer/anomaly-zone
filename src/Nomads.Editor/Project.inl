// Editor-only startup. The engine sets the working directory to the parent of bin.
namespace {
struct EditorRuntime {
 EditorRuntime(){ SetEnvironmentVariableW(L"SteamAppId", L"41700"); }
} editorRuntime;
}
