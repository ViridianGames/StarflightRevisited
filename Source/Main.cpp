///////////////////////////////////////////////////////////////////////////
//
// Name:     MAIN.CPP
// Author:   Anthony Salter
// Date:     2/03/05
// Purpose:  Contains the entry point for the program.
//
///////////////////////////////////////////////////////////////////////////

#include "../Geist/Source/Globals.h"
#include "../Geist/Source/Engine.h"
#include "../Geist/Source/StateMachine.h"
#include "raylib.h"
#include <cstring>
#include <string>
#include <memory>
#include <filesystem>

#include "GameGlobals.h"
#include "ArtState.h"
#include "BankState.h"
#include "CrewAssignmentState.h"
#include "MainMenuState.h"
#include "OperationsState.h"
#include "PersonnelState.h"
#include "PreflightState.h"
#include "ShipConfigState.h"
#include "StarportState.h"
#include "ObjectTreeState.h"
#include "PlanetScanState.h"
#include "TitleState.h"
#include "TradeDepotState.h"
#include "WarningState.h"

#include "rlgl.h"

#define RLGL_IMPLEMENTATION
#define RLGL_SOFT_RENDER

#ifdef _WIN32
// Forward declare Windows types and functions we need
typedef void* HWND;
typedef void* HICON;
typedef void* HMODULE;
typedef void* HINSTANCE;
#ifdef _WIN64
typedef long long LONG_PTR;
#else
typedef long LONG_PTR;
#endif
typedef LONG_PTR LRESULT;
typedef LONG_PTR LPARAM;
typedef unsigned int UINT;

#define MAKEINTRESOURCE(i) ((char*)((unsigned long long)((unsigned short)(i))))
#define WM_SETICON 0x0080
#define ICON_SMALL 0
#define ICON_BIG 1
#define IMAGE_ICON 1
#define LR_DEFAULTSIZE 0x0040
#define LR_SHARED 0x8000

extern "C" {
	__declspec(dllimport) HWND __stdcall GetActiveWindow(void);
	__declspec(dllimport) HICON __stdcall LoadIconA(HINSTANCE hInstance, const char* lpIconName);
	__declspec(dllimport) HMODULE __stdcall GetModuleHandleA(const char* lpModuleName);
	__declspec(dllimport) LRESULT __stdcall SendMessageA(HWND hWnd, UINT Msg, LPARAM wParam, LPARAM lParam);
}

#define LoadIcon LoadIconA
#define GetModuleHandle GetModuleHandleA
#define SendMessage SendMessageA
#endif


using namespace std;
using namespace std::filesystem;

int main(int argv, char** argc)
{
   // Create global engine instance
   g_Engine = std::make_unique<Engine>();

   // Initialize with configuration file
   g_Engine->Init("engine.cfg");

	// Create global objects
	g_drawScale = g_Engine->GetInputScale();

	InitGameFonts();

   // Create and register states
   TitleState* titleState = new TitleState();
   titleState->Init("");
   g_StateMachine->RegisterState(STATE_TITLESTATE, titleState, "TitleState");

	PlanetScanState* planetScanState = new PlanetScanState();
	planetScanState->Init("");
	g_StateMachine->RegisterState(STATE_PLANETSCANSTATE, planetScanState, "PlanetScanState");

	ObjectTreeState* objectTreeState = new ObjectTreeState();
	objectTreeState->Init("");
	g_StateMachine->RegisterState(STATE_OBJECTTREESTATE, objectTreeState, "ObjectTreeState");

	ArtState* artState = new ArtState();
	artState->Init("");
	g_StateMachine->RegisterState(STATE_ARTSTATE, artState, "ArtState");

	WarningState* warningState = new WarningState();
	warningState->Init("");
	g_StateMachine->RegisterState(STATE_WARNINGSTATE, warningState, "WarningState");

	MainMenuState* mainMenuState = new MainMenuState();
	mainMenuState->Init("");
	g_StateMachine->RegisterState(STATE_MAINMENUSTATE, mainMenuState, "MainMenuState");

	StarportState* starportState = new StarportState();
	starportState->Init("");
	g_StateMachine->RegisterState(STATE_STARPORTSTATE, starportState, "StarportState");

	OperationsState* operationsState = new OperationsState();
	operationsState->Init("");
	g_StateMachine->RegisterState(STATE_OPERATIONSSTATE, operationsState, "OperationsState");

	BankState* bankState = new BankState();
	bankState->Init("");
	g_StateMachine->RegisterState(STATE_BANKSTATE, bankState, "BankState");

	PersonnelState* personnelState = new PersonnelState();
	personnelState->Init("");
	g_StateMachine->RegisterState(STATE_PERSONNELSTATE, personnelState, "PersonnelState");

	CrewAssignmentState* crewAssignmentState = new CrewAssignmentState();
	crewAssignmentState->Init("");
	g_StateMachine->RegisterState(STATE_CREWASSIGNMENTSTATE, crewAssignmentState, "CrewAssignmentState");

	TradeDepotState* tradeDepotState = new TradeDepotState();
	tradeDepotState->Init("");
	g_StateMachine->RegisterState(STATE_TRADEDEPOTSTATE, tradeDepotState, "TradeDepotState");

	ShipConfigState* shipConfigState = new ShipConfigState();
	shipConfigState->Init("");
	g_StateMachine->RegisterState(STATE_SHIPCONFIGSTATE, shipConfigState, "ShipConfigState");

	PreflightState* preflightState = new PreflightState();
	preflightState->Init("");
	g_StateMachine->RegisterState(STATE_PREFLIGHTSTATE, preflightState, "PreflightState");

   g_StateMachine->MakeStateTransition(STATE_TITLESTATE);

   // Main game loop
   while (!g_Engine->m_Done && !WindowShouldClose())
   {
      g_Engine->Update();
      g_Engine->Draw();
   }

   // Cleanup
   ShutdownGameFonts();
   g_Engine->Shutdown();

   return 0;
}
