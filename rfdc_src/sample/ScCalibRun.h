// ScCalibRun.h - state of the Calibration tab passes (18.12.2026, C:\rx\TASK_artus_studio_calibration_tab.md).
// Included by sampleDlg.h after the Usgfw2 headers (FREQUENCY3). The member functions are in ScCalibRun.cpp.
#pragma once
#include <string>
#include <vector>
#include <thread>
#include <atomic>
#include "ScCalibMath.h"
#include "ScCalibPage.h"
#include "ScDisplay.h"
#include "ScRfWin.h"

struct ScCalPosRes { bool done = false; std::wstring qc; double corr = 0, excl = 0, env = 0; int tries = 0; bool qcOk = false; };

struct ScCalPoint
{
	FREQUENCY3 f{};                 // standard SDK value (get_Values item)
	long densVal = 0; std::wstring dens;
	double focusTarget = 0;         // mm, the nearest allowed zone is used
	int powerTag = 0;               // 0 P0, 1 nearest to P0 - 10 dB, 2 nearest to P0 - 6 dB
	long powerAct = 0; double focusAct = 0; long freqAct = 0; bool actSet = false;   // read back at the first position
	std::vector<std::vector<double>> posP; std::vector<ScCalPosRes> pos;
	std::vector<double> z, pMed, pCal; double spreadRms = 0, spreadMax = 0;
	bool noiseSub = false; int limited = 0; double penetration = -1; std::wstring file;
	bool vDone = false; double vGray = 0, vExp = 0, vErr = 0; std::wstring vNote;
};

struct ScCalAir
{
	FREQUENCY3 f{}; long densVal = 0; std::wstring dens;
	long powerAct = 0; double focusAct = 0; bool done = false; int tries = 0;
	ScCal::NoiseResult n; ScCal::LensResult lens; std::wstring file, layersFile;
};

enum ScCalKind { CK_NONE = 0, CK_PHANTOM, CK_AIR, CK_VERIFY };
enum ScCalStage { CST_IDLE = 0, CST_CONTINUE, CST_SET, CST_SETTLE, CST_GRAB, CST_CALC };

struct ScCalSaved
{
	bool ok = false;
	FREQUENCY3 f{}; bool fOk = false;
	LONG focusMode = 0, focusSet = 0; std::vector<LONG> focusState; bool focusOk = false;
	LONG power = 0, dens = 0, depth = 0, scan = 0, icon = 0; bool powerOk = false, densOk = false, depthOk = false, scanOk = false, iconOk = false;
	int src = 4; ScRfWin win; bool winOk = false; bool aci = false, own = false;
};

struct ScCalRun
{
	ScCalKind kind = CK_NONE; ScCalStage st = CST_IDLE;
	std::vector<ScCalPoint> pts;    // phantom grid
	std::vector<ScCalPoint> vPts;   // Verify: the points of the verified set
	std::vector<ScCalAir> air;
	int k = 0, pos = 0, npos = 3, tries = 0, id = 0, raw = 5, skip = 10, frames = 20, vFrames = 5;
	ULONGLONG t0 = 0, tStart = 0;
	long depthVal = 0;
	std::wstring setDir;            // set of this program run (phantom and / or air)
	bool setHasPhantom = false, setHasAir = false;
	std::wstring probe, serial, apod, phantom, temp, comment, created;
	std::wstring verifyDir;         // set used by Verify
	ScCalSaved saved;
	std::thread worker;
	// results of the worker (read on the main thread after join)
	bool rOk = false; std::wstring rErr; ScCal::LevelResult rLev; ScCal::NoiseResult rNoise; ScCal::LensResult rLens;
	double rGray = 0, rExp = 0, rErrDb = 0; std::wstring rRaw;
	int rStripC0 = 0, rStripC1 = 0; std::wstring rStripNote;   // 18.12d: beams of the strip used by the worker
	std::vector<ScCalVRow> vRows; std::wstring vTitle;
	std::wstring minus6;            // -6 dB check text
	double minus6Max = -1;
	std::vector<std::wstring> log;  // short history for summary.json
	bool Running() const { return kind != CK_NONE; }
};
