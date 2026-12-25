// AciCompound.h - rolling spatial compound of Hilbert I+Q subframes in the ACI chain, before L
// (C:\rx\TASK_artus_studio_compound.md, 18.12.2026). Reference: C:\rx\aci_chain\compound.py (the same formulas):
//   grid of the output = grid of the 0 deg subframe (its beams, its samples);
//   steered subframe at an output point (x, z): corrected r = z / cos(th), x_beam = x - z tan(th) + d(th);
//                                              naive     r = z,          x_beam = x - z sin(th), no d, no level correction;
//   bilinear interpolation of the intensity P = I^2 + Q^2 (I, Q + 0.5 with iq_bias_fix); outside the beams / samples - not used;
//   level correction of steered subframes (corrected, calibrated frequency): P *= 10^((a0 + a1 z) / 10);
//   Pc = sum(P) / n, n - subframes covering the point; L = 20 lg(sqrt(Pc) + level_floor).
// 21.12 motion gate (TASK_artus_studio_compound_motion_gate.md, reference C:\rx\aci_chain\compound_motion.py): block correlation of each
//   subframe with the previous one of its angle -> map m on the 0 deg grid -> P_out = (1 - m) P_compound + m P_newest (tools\compound_motion_test).
// 22.12 (TASK_artus_studio_compound_gate_fill.md): noise blocks get m from the reliable ones (gate_fill), P_newest blends smoothly at the
//   coverage edge of the newest steered subframe (gate_edge_mm). gate_fill = 0 and gate_edge_mm = 0 -> the b652378 output.
// 22.12b (TASK_artus_studio_compound_rules.md, reference C:\rx\aci_chain\compound_rules.py + compound_pyramid.py): rule of the sum
//   mean | sdk_pyramid (port of CScanConverter2D::FinishScanConversion, Usgfw2 ScanConverter2D.cpp, gray levels at Gain / DR / TGC,
//   its own motion detector) | pyramid_db (the same pyramid on u = 68.5 + 256/60 max(L - P_cal + T, -32), common m);
//   gate_target center (steered subframes go to the last 0 deg one where m > 0) | newest (as before); gate_max: m = min(m, gate_max).
//   rule = mean + gate_target = newest: the old path (Calc), bit for bit. Pyramid grid: isotropic 0.08 mm (area mean).
// No UI / SDK dependencies: the same file is built into ArtUs Studio and tools\compound_test.
#pragma once
#include <vector>
#include <string>
#include <cstdint>
#include <cstddef>
#include <utility>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <functional>
#include <chrono>

enum { ACI_COMP_CORRECTED = 0, ACI_COMP_NAIVE = 1 };
const wchar_t* AciCompGeomName(int g);        // "corrected" / "naive" (ini)
const wchar_t* AciCompGeomTitle(int g);       // "Corrected" / "Naive" (interface)
int AciCompGeomFromName(const wchar_t* s);    // -1 - unknown
// 22.12b compound rules
enum { ACI_RULE_MEAN = 0, ACI_RULE_SDK_PYRAMID = 1, ACI_RULE_PYRAMID_DB = 2, ACI_RULE_COUNT = 3 };
enum { ACI_GT_CENTER = 0, ACI_GT_NEWEST = 1, ACI_GT_COUNT = 2 };
const wchar_t* AciCompRuleName(int r);        // "mean" / "sdk_pyramid" / "pyramid_db" (ini)
const wchar_t* AciCompRuleTitle(int r);       // "Mean" / "SDK pyramid" / "Pyramid dB" (interface)
int AciCompRuleFromName(const wchar_t* s);    // -1 - unknown
const wchar_t* AciCompTargetName(int t);      // "center" / "newest" (ini)
const wchar_t* AciCompTargetTitle(int t);     // "Center" / "Newest" (interface)
int AciCompTargetFromName(const wchar_t* s);  // -1 - unknown

struct AciCompParams
{
	bool enabled = true;                       // ini [compound] enabled
	int geom = ACI_COMP_CORRECTED;             // ini [compound] geometry
	std::vector<std::pair<double, double>> offsets{ { -10.0, 0.234 }, { 10.0, -0.206 } };   // angle deg -> d mm (ini offsets_mm)
	double offsetsFreqHz = 10000000;           // offsets and level correction are valid at this frequency only
	double a0 = 0.417, a1 = 0.05657;          // level correction of steered subframes, dB = a0 + a1 * z (mm)
	double cycleTimeoutS = 0.5;                // gap between the newest and the oldest subframe -> buffer reset
	// 21.12 motion gate (TASK_artus_studio_compound_motion_gate.md; reference C:\rx\aci_chain\compound_motion.py)
	bool gate = true;                          // ini motion_gate
	double gateBlockMm = 2.0;                  // gate_block_mm: correlation blocks and Gaussian sigma of the map
	double gateCHi = 0.90, gateCLo = 0.60;     // gate_c_hi / gate_c_lo: m = clip((c_hi - c) / (c_hi - c_lo), 0, 1)
	double gateReleaseCycles = 3.0;            // gate_release_cycles: release time constant, cycles
	double gateSnrDb = 16.0;                   // gate_snr_db: blocks below noise + this are stationary (task: 6; 16 - see the report)
	bool showMotion = false;                   // show_motion: tint of blocks with m > 0.5 (display only)
	// 22.12 (TASK_artus_studio_compound_gate_fill.md; compound_motion.py fill_noise / edge_weight)
	bool gateFill = true;                      // gate_fill: noise blocks get m from the reliable blocks around (0 - stationary, as b652378)
	double gateFillMm = 4.0;                   // gate_fill_mm: Gaussian sigma of that fill, radius 2 sigma; none there -> median of reliable
	double gateEdgeMm = 2.0;                   // gate_edge_mm: P_newest goes smoothly to the next subframe over this width at the coverage edge (0 - hard)
	// 22.12b (TASK_artus_studio_compound_rules.md). Defaults of the struct = the old behaviour (tests of the older vectors);
	// the ini defaults are rule=pyramid_db, gate_target=center, gate_max=1 (sampleDlg ScCompLoadIni).
	int rule = ACI_RULE_MEAN;                  // ini rule
	int gateTarget = ACI_GT_NEWEST;            // ini gate_target
	double gateMax = 1.0;                      // ini gate_max: m = min(m, gate_max)
	// 22.12d (TASK_artus_studio_compound_panel.md, reference C:\rx\aci_chain\compound_mc.py): motion compensation and the tuning
	// of the Compound tab. Struct defaults = the behaviour of TASK_artus_studio_compound_rules (motion_comp off, constants as before);
	// ini defaults: motion_comp=1 (or 0 if the time requirement is not met, see the report). None of these resets the buffer.
	bool motionComp = false;                   // ini motion_comp: subframes moved to the time of the newest one
	double mcSearchMm = 10.0;                  // ini mc_search_mm: global shift search +-mc_search_mm lateral, +-mc_search_mm/4 axial, per cycle
	// 23.12 (TASK_artus_studio_tracking_fast.md): two acceptance thresholds (the old mc_min_corr is not read)
	double mcMinCorrTrack = 0.45;              // ini mc_min_corr_track: search around the prediction (+-3 mm lateral, +-0.6 mm axial)
	double mcMinCorrFull = 0.60;               // ini mc_min_corr_full: full search (start / lost), + confirmation by registration (rc >= 0.6)
	bool mcRefine = true;                      // ini mc_refine: each moved subframe registered to the newest one (one global dx, dz)
	double gateSens = 50.0;                    // ini gate_sensitivity 0..100 (Sensitivity): c_hi, c_lo + (sens - 50) / 50 * 0.2
	double pyrSpeckle = 0.20;                  // ini pyr_smoothing 0..1 (Smoothing / 100): SPECKLE_STRENGTH of the pyramid
	double pyrEdge = 1.0;                      // ini pyr_edges 0..1 (Edges / 100): EDGE_STRENGTH
	double pyrSelect = 1.0;                    // ini pyr_reflectors 0..1 (Reflectors / 100): SELECT_STRENGTH
	double pyrDetail = 1.0;                    // ini pyr_detail 0..1.5 (Detail / 100): weight of the returned fine detail (F - fill)
	// 24.12 (TASK_artus_studio_tracking_latency.md, 4.2): with motion compensation the power P = I^2 + Q^2 is averaged over mcAxialAvg
	// consecutive samples of the beam (mean, not decimation) and the whole compound (tracking, rule, pyramid) and the output L are on
	// S / mcAxialAvg rows, dz * mcAxialAvg, z0 + dz (mcAxialAvg - 1) / 2. 1 - as before. Struct default 1, ini default 3. A change resets.
	int mcAxialAvg = 1;                        // ini mc_axial_avg
	// 24.12 (TASK_artus_studio_speed2.md, 2.2): the same axial power mean for the whole chain and every preset (ini [aci] axial_avg 1..3,
	// ACI tab "Axial average"); with motion compensation the larger of axialAvg and mcAxialAvg is used. A change resets.
	int axialAvg = 1;                          // ini [aci] axial_avg
#define ACI_HAS_AXIAL_AVG 1
	// 24.12c (TASK_artus_studio_tracking_contact.md; reference C:\rx\aci_chain\contact.py, compound_trk.py): probe contact and the entry
	// into the tracking (motion compensation only). None of these resets the buffer.
	double contactOnDb = 12.0;                 // ini contact_on_db: a line comes into contact when its median SNR (6..20 mm) > this
	double contactOffDb = 8.0;                 // ini contact_off_db: and leaves it when < this
	double contactMinLines = 0.3;              // ini contact_min_lines: share of the 16 lines in contact below which the tracking is off
	int mcEnterCount = 4;                      // ini mc_enter_count: consecutive accepted consistent estimates to switch the compensation on
	double SensShift() const { return (gateSens - 50.0) / 50.0 * 0.2; }
	bool operator==(const AciCompParams& o) const;
	bool operator!=(const AciCompParams& o) const { return !(*this == o); }
	std::wstring OffsetsText() const;          // "-10:0.234,10:-0.206"
	static bool ParseOffsets(const std::wstring& s, std::vector<std::pair<double, double>>& out, std::wstring* err);
};

// one subframe: sample (l, beam c) in I[c*beamStride + l*sampleStride] (int16), as AciInput
struct AciCompSub
{
	const int16_t* I = nullptr;
	const int16_t* Q = nullptr;
	ptrdiff_t beamStride = 0, sampleStride = 0;
	int S = 0, B = 0;                          // samples per beam, beams
	double dzMm = 0, x0Mm = 0, xStepMm = 0, z0Mm = 0;   // x of beam j = x0 + j * xStep (signed step)
	double angleRad = 0;
	const double* beamX = nullptr;             // x of each beam, mm (B values; the device gives them per beam, they are not exactly
	                                           // uniform: up to 0.001 mm); null - x0 + j * xStep
};

// 21.12 motion gate: block map M on the block grid of the 0 deg subframe (for the display tint and the status)
struct AciGateMap
{
	int S = 0, B = 0, nbz = 0, nbx = 0;        // grid of the subframe, blocks
	std::vector<float> M;                      // [nbz][nbx]
	std::vector<int> ez, ex;                   // block edges in samples / beams (nbz + 1, nbx + 1)
	bool Valid() const { return nbz > 0 && nbx > 0 && (int)M.size() == nbz * nbx && (int)ez.size() == nbz + 1 && (int)ex.size() == nbx + 1; }
};

class AciCompound
{
public:
	AciCompound() = default;
	~AciCompound();
	AciCompound(const AciCompound&) = delete;
	AciCompound& operator=(const AciCompound&) = delete;
	void SetThreads(int n) { m_threads = n < 1 ? 1 : (n > 8 ? 8 : n); }
	// parameters, transmit frequency (Hz; 0 - unknown), level floor, I/Q bias (0.5 with iq_bias_fix): any change resets the buffer
	void Configure(const AciCompParams& p, double freqHz, float levelFloor, float bias);
	void Reset(const wchar_t* why);
	// rolling buffer: keeps the last subframe of each angle (key = angle rounded to 0.1 deg). Returns
	//   1 - output computed: L [S][B] (and n [S][B] if not null) on the grid of the 0 deg subframe;
	//   0 - the set of angles is not complete yet (no output for this subframe);
	//   2 - the set has no 0 deg subframe: compound not possible, the caller shows the subframe alone;
	//  -1 - error (why).
	int Add(const AciCompSub& s, long long tUs, std::vector<float>& L, std::vector<uint8_t>* n = nullptr, std::wstring* why = nullptr);
	// 22.12e (TASK_artus_studio_pc_hilbert.md, section 3): Add = Intake + Output.
	// Intake - every subframe that arrives: P, geometry, level correction and all "previous subframe of the same angle" state
	//   (motion gate update, motion compensation images and estimate); 0 - taken, -1 - error. No output.
	// Output - rule, compensation and the output from the newest state (the last Intake); returns as Add (1 / 0 / 2 / -1).
	// Several Intake calls without Output = outputs skipped (the caller counts them); the state is the same as with outputs.
	int Intake(const AciCompSub& s, long long tUs, std::wstring* why = nullptr);
	int Output(std::vector<float>& L, std::vector<uint8_t>* n = nullptr, std::wstring* why = nullptr);
	double IntakeMs() const { return m_msIntake; }   // last Intake, ms
	double OutputMs() const { return m_msOutput; }   // last Output, ms (rule + compensation + output)
	long long Intakes() const { return m_intakes; }
	long long SpanUs() const;                        // newest - oldest subframe time in the buffer, us (age of the oldest angle)
	// 24.12 (TASK_artus_studio_tracking_latency.md): rows averaged into one (1 / mc_axial_avg with motion compensation) and the grid of
	// the output L of the last Intake (S rows, dz, z0 of its first row; = the subframe grid when the factor is 1)
	static int AxialFactor(const AciCompParams& p);
	int OutS() const { return m_geo.S; }
	double OutDzMm() const { return m_geo.dz; }
	double OutZ0Mm() const { return m_geo.z0; }
	long long NewestUs() const;                      // time of the newest subframe in the buffer (tUs of Intake), 0 - none
	// 24.12 (TASK_artus_studio_tracking_latency.md, 4.6): Intake and Output in different threads, each with its own AciCompound.
	// CopyStateFrom - everything Output reads, from the instance that made the Intake (slots: only the changed ones are copied,
	// by their version); the Output side keeps its own state (SDK detector, last compensated L, caches of the maps / pyramids).
	// Intake -> CopyStateFrom -> Output gives the same output as Intake -> Output on one instance (bit for bit).
	void CopyStateFrom(const AciCompound& o);
	// what Output would return now without computing it (1 ready, 0 set not complete - counted as waiting, 2 no 0 deg, -1 error)
	int OutputReady(std::wstring* why = nullptr);
	// one-shot (tests): subs - one 0 deg subframe and steered ones, same geometry
	bool Compute(const std::vector<AciCompSub>& subs, std::vector<float>& L, std::vector<uint8_t>* n, std::wstring* why);

	// state (for the status line, header.json and the log)
	std::vector<double> AnglesDeg() const;     // learned set of angles, deg (sorted); empty - not learned yet
	bool SetKnown() const { return m_setKnown; }
	bool LevelOn() const { return m_levelOn; } // level correction applied in the last output
	bool OffsetsOn() const { return m_offOn; } // calibrated offsets applied in the last output
	const std::wstring& CalibNote() const { return m_calNote; }   // "not calibrated for 13.3 MHz / 10 deg" or empty
	double LastMs() const { return m_lastMs; } // last output: P of the subframe + warp + mean + L
	double LastPMs() const { return m_msP; }   // parts of LastMs: P = I^2 + Q^2 of the new subframe, warp + mean + L
	double LastWarpMs() const { return m_msW; }
	long long Outputs() const { return m_outputs; }
	long long Waiting() const { return m_waiting; }   // subframes without output (set not complete)
	long long Resets() const { return m_resets; }
	const std::wstring& LastReset() const { return m_lastReset; }
	const AciCompParams& Params() const { return m_p; }
	double FreqHz() const { return m_freqHz; }

	// 21.12 motion gate. Noise profile N(r) (dB of 10 lg(I^2 + Q^2), r - depth along the beam, mm; noise_*.csv of the active set);
	// empty - no noise mask. A change resets the gate map.
	void SetNoise(const std::vector<double>& z, const std::vector<double>& v);
	bool NoiseOn() const { return m_nz.size() >= 2 && m_nz.size() == m_nv.size(); }
	bool GateActive() const { return m_gateUse; }          // the last output was blended with the motion map
	double GateMs() const { return m_msGate; }             // last subframe: L + block correlation + map update (the blend is in LastWarpMs)
	double GateMean() const;                               // mean of the block map M (share of the image in motion)
	int GateNoiseBlocks() const { return m_gNoise; }       // blocks of the last update below noise + gate_snr_db
	int GateFillMedianBlocks() const { return m_gFillMed; } // 22.12: noise blocks of the last update filled with the median (no reliable block within 2 gate_fill_mm)
	int GateBlocks() const { return m_gg.nbz * m_gg.nbx; }
	void GetGateMap(AciGateMap& m) const;
	void SetPixelMapOut(std::vector<float>* p) { m_mOut = p; }   // tests: pixel map m [S][B] of every output (0 without the gate)
	// 24.12c tests: the two parts of a blend output of Tracking (step 1 / 2): Steady and compensated (left empty otherwise)
	void SetBlendPartsOut(std::vector<float>* steady, std::vector<float>* mc, std::vector<float>* mcBase = nullptr) { m_dbgSteady = steady; m_dbgMc = mc; m_dbgBase = mcBase; }
	const std::vector<double>& GateLastC() const { return m_gC; }   // tests: block correlations of the last update (1 in noise)

	// 22.12b compound rules. Row offsets of the ACI chain on the native rows of the 0 deg subframe (z = z0 + i dz):
	//   offX[i] = -P_use(z) + T(z) (pyramid_db: u = 68.5 + 256/60 max(L + offX, -32));
	//   offG[i] = offX[i] + (G - 46) + TGC(z), dr - DR (sdk_pyramid: gray = 68.5 + 256/DR (L + offG));
	// sizes other than S -> 0 (no profiles: noted in RuleNote). Changing them does not reset the buffer.
	void SetRowOffsets(const std::vector<double>& offX, const std::vector<double>& offG, double dr);
	double RuleMs() const { return m_msRule; }   // last output: the rule part (warp of the subframes + pyramid), in LastWarpMs
	int RuleUsed() const { return m_ruleUsed; }  // rule of the last output (ACI_RULE_*)
	bool CenterUsed() const { return m_centerUsed; }   // the last output used gate_target = center (gate active, rule != sdk_pyramid)
	const std::wstring& RuleNote() const { return m_ruleNote; }   // "no P_cal / T profiles: offsets 0" or empty
	double SdkGateMean() const { return m_sgMean; }   // sdk_pyramid: mean (1 - g) of its motion detector in the last output
	const double* RuleParts() const { return m_rt; }  // tests: ms of the last CalcRules: 0 row pass, 1 lo grid (vertical), 2 -, 3 SDK detector, 4 pyramid, 5 output

	// 22.12d motion compensation (TASK_artus_studio_compound_panel.md; compound_mc.py). State of the last output:
	bool McActive() const { return m_mcUsed; }          // the last output was motion compensated
	double McCorr() const { return m_mcCorr; }          // global correlation of the last estimate (0..1; -1 none yet)
	double McSpeedMmS() const { return m_mcSpeed; }     // speed of the last estimate at the frame centre, mm/s
	double McDxMm() const { return m_mcDx; }            // last estimate: shift per cycle at the frame centre, lateral / axial, mm
	double McDzMm() const { return m_mcDz; }
	double McMs() const { return m_msMc; }              // last subframe: warp + estimate + shift + weights, ms (part of LastMs)
	double McMean() const { return m_mcMean; }          // mean m of the last compensated output (misregistration to the newest)
	// 23.12 (TASK_artus_studio_tracking_fast.md): state of the tracking
	int McStep() const { return m_trkNb; }              // 0 - compensated, 3 - Steady (24.12c: no gate), 1 / 2 - blend (entry or exit)
	int McMode() const { return m_est.mode; }           // estimate of the last subframe: 1 - tracking, 2 - full search, 0 - none
	bool McAccepted() const { return m_estThis && m_est.ok; }   // the estimate of the last subframe was accepted
	bool McEstimated() const { return m_estThis; }      // an estimate was made for the last subframe
	double McConfirm() const { return m_est.rc; }       // full search: registration of the confirmation (-1 none)
	int McClampCells() const { return m_mcClamp; }
	double CycleMs() const { return m_cycleMs; }        // time between the newest subframe and the previous one of its angle, ms
	// Hold to compare: the output is the 0 deg subframe alone while on (no reset of the buffer; motion estimates go on)
	void SetHoldZero(bool on) { m_holdZero = on; }
	bool HoldZero() const { return m_holdZero; }
	// 24.12c (TASK_artus_studio_tracking_contact.md): contact of the newest subframe (16 lines), lateral observability, entry run
	enum { kContactLines = 16 };
	int ContactLines() const { return m_conN; }           // lines in contact of the newest subframe (of 16); 16 when not measurable
	double ContactMedianDb() const { return m_conMed; }   // median over the lines of their median SNR, dB (-999: not measurable)
	bool ContactMeasured() const { return m_conMeas; }    // false: depth too small / no samples - contact assumed
	bool ContactNoiseProfile() const { return m_conProf; } // the noise profile was used (else the lowest 10 % of the depth)
	bool ContactOk() const { return m_conN >= m_p.contactMinLines * kContactLines - 1e-9; }
	unsigned ContactMask() const { return m_conMask; }    // bit l - line l in contact (newest subframe)
	bool McLatObservable() const { return !m_estThis || m_est.latObs; }   // estimate of the last subframe: lateral shift observable
	double McKx() const { return m_est.kx; }              // curvatures of the correlation peak of the last estimate (lateral / axial)
	double McKz() const { return m_est.kz; }
	int McRun() const { return m_trkRun; }               // consecutive accepted consistent estimates
	bool McEngaged() const { return m_trkEngaged; }      // the compensation is on (run >= mc_enter_count with an accepted estimate)
	// tests: estimate of the last subframe (mm per cycle, model on the 0.16 mm grid: dx = p0 + p1 zn + p2 zn^2 + p3 xn, the same for dz)
	const double* McModel() const { return m_mcPar; }   // [0..3] dx, [4..7] dz, mm over the interval m_mcDt
	// 22.12f (TASK_artus_studio_speed.md): time of the stages of the last Intake, ms (-1: not run); the Output parts are RuleParts
	enum { ST_P = 0, ST_GATE_L = 1, ST_GATE_MAP = 2, ST_MC_GRID = 3, ST_MC_SEARCH = 4, ST_MC_SHIFTPREV = 5, ST_COUNT = 6 };
	double StageMs(int k) const { return k >= 0 && k < ST_COUNT ? m_stg[k] : -1.0; }
	static const char* StageName(int k);
	// 25.12 (TASK_artus_studio_noise.md, item 5): shift estimate on every n-th set of angles only (1 - every set, as before); no reset
	void SetMcEstEvery(int n) { m_mcEvery = n < 1 ? 1 : n; }
	int McEstEvery() const { return m_mcEvery; }
	long long McThinned() const { return m_mcThinned; }   // subframes taken without an estimate because of the thinning

private:
	int m_mcEvery = 1; long long m_cycCnt = 0, m_mcThinned = 0;
	double m_stg[ST_COUNT] = { -1, -1, -1, -1, -1, -1 };
	struct Geo { int S = 0, B = 0; double dz = 0, x0 = 0, xs = 0, z0 = 0; bool operator==(const Geo& o) const { return S == o.S && B == o.B && dz == o.dz && x0 == o.x0 && xs == o.xs && z0 == o.z0; } };
	struct Slot { int key = 0; double th = 0; std::vector<float> P; std::vector<double> bx; long long t = 0; std::vector<float> Lg;   // Lg: 10 lg(P + 1) (gate)
	              // 22.12d motion compensation: motion grid images of this subframe (b1, b2 bands, Lm level, vm coverage) and of the previous
	              // subframe of the same angle (b1p, vmp at time tp)
	              bool mcOk = false; std::vector<double> b2, b2h, Lm, Pm; std::vector<uint8_t> vm;     // 23.12: Pm intensity, b2h 2 x 2 mean of b2 (0.32 mm)
	              bool mcPrev = false; std::vector<double> b2p, Lmp; std::vector<uint8_t> vmp; long long tp = 0;    // 23.12: previous b2, Lm, vm
	              long long ver = 0;      // 24.12: version - new on every change of the slot (CopyStateFrom copies changed slots only)
	              unsigned cl = 0xFFFFu;      // 24.12c: lines in contact at the intake of this subframe (bit l), 0xFFFF - all
	              std::vector<uint8_t> cmk; };   // 24.12c: motion cells whose line is in contact (empty: all lines in contact)
	long long m_verCtr = 0;               // 24.12: version counter of the slots (never reset)
	long long m_inResets = -1;            // 24.12: Output side - resets of the Intake instance seen by CopyStateFrom
	struct GateGrid
	{
		int S = 0, B = 0, nbz = 0, nbx = 0; double dz = 0, step = 0, blk = 0;
		std::vector<int> ez, ex, bj;           // edges; block column of every beam
		std::vector<double> cz, cx;            // block centres (fractional sample / beam index)
		double sigZ = 0, sigX = 0;
		std::vector<int> pi0, pj0; std::vector<float> pa, pb;   // pixel map: block row / column and weights of every sample / beam
	};
	void GateGridFor(int S, int B, double dz, double step, GateGrid& g) const;
	void GateUpdate(const Slot& sl, const std::vector<float>& Lnew, const Slot* ref);
	static double FracIdx(const std::vector<double>& c, double f);
	double NoiseAt(double r) const;
	struct RowMap { int i0; float fi; double shift; float lev; bool ok; float wr; float dd; double ci, levd; };   // per output row of one steered subframe; wr - 22.12 edge weight of the depth edge;
	                                                                                           // dd - 22.12b distance to the last sample, mm (rule edge weights)
	void ToP(const AciCompSub& s, std::vector<float>& P, int f = 1);   // 24.12: f > 1 - mean of f consecutive samples (S / f rows)
	bool Calc(const std::vector<const Slot*>& sl, std::vector<float>& L, std::vector<uint8_t>* n, std::wstring* why);
	void PrepMaps(const std::vector<const Slot*>& sl);
	double OffsetFor(double deg, bool& found) const;
	void Par(int n, const std::function<void(int, int)>& f);   // rows 0..n split over m_threads (worker threads kept between calls)
	void StopPool();
	std::vector<std::thread> m_pool;
	std::mutex m_pm; std::condition_variable m_pcv, m_pdone;
	const std::function<void(int, int)>* m_job = nullptr; int m_jobN = 0, m_jobParts = 0, m_jobLeft = 0; long long m_jobGen = 0; bool m_poolStop = false;

	AciCompParams m_p;
	double m_freqHz = 0;
	float m_floor = 0.5f, m_bias = 0.0f;
	int m_threads = 4;
	Geo m_geo; bool m_geoSet = false;
	std::vector<Slot> m_slots;
	std::vector<int> m_set; bool m_setKnown = false;
	// maps (rebuilt on geometry / angle / parameter change)
	std::vector<int> m_mapKeys; Geo m_mapGeo; bool m_mapOk = false; std::vector<double> m_mapBx;
	std::vector<std::vector<RowMap>> m_maps;   // [steered k][row]
	bool m_levelOn = false, m_offOn = false;
	std::wstring m_calNote;
	std::vector<double> m_acc; std::vector<uint8_t> m_n;
	double m_lastMs = 0, m_msP = 0, m_msW = 0;
	std::vector<double> m_u;                   // beam j of the 0 deg subframe in beam units of the steered ones: (x_j - x_0) / step
	std::vector<float> m_e; double m_eMax = 0; // e_j = u_j - j (beam positions not exactly uniform), its max |e_j|
	std::vector<float> m_uf;                   // 22.12f: (float)u_j
	long long m_outputs = 0, m_waiting = 0, m_resets = 0;
	std::wstring m_lastReset;
	// 21.12 motion gate
	std::vector<double> m_nz, m_nv;            // noise profile
	GateGrid m_gg; bool m_ggOk = false;
	std::vector<double> m_gM;                  // block map on the 0 deg grid [nbz][nbx]
	std::vector<double> m_gC;                  // last block correlations
	std::vector<double> m_gS;                  // block sums [7][nbz*nbx] (scratch)
	int m_gNoise = 0, m_gFillMed = 0;
	std::vector<double> m_mapStep;             // 22.12: |beam step| mm of each steered subframe of m_maps (edge weight)
	bool m_gateUse = false;
	double m_msGate = 0;
	std::vector<float> m_Lnew;
	std::vector<float>* m_mOut = nullptr;

	// 22.12b compound rules (compound_rules.py, compound_pyramid.py)
public:
	struct Img { int h = 0, w = 0; std::vector<float> d; void Set(int hh, int ww) { h = hh; w = ww; d.assign((size_t)hh * ww, 0.0f); }
	             float* Row(int y) { return d.data() + (size_t)y * w; } const float* Row(int y) const { return d.data() + (size_t)y * w; } };
private:
	bool CalcRules(const std::vector<const Slot*>& sl, std::vector<float>& L, std::vector<uint8_t>* n, std::wstring* why);
	void Rows(int n, const std::function<void(int, int)>& f);     // Par for n >= 64 rows, else in this thread
	void LoPrep(int S, int B, double dz, double step);
	void LoVert(const std::vector<float>& hs, const std::vector<float>* hc, Img& lo, std::vector<uint8_t>* vlo);   // vertical part of the area mean
	void Fuse(const std::vector<Img*>& sub, Img& F, Img& fill);
	void SdkGateApply(std::vector<Img*>& sub, const std::vector<std::vector<uint8_t>*>& val, const std::vector<int>& keys, int jc);
	std::vector<double> m_offX, m_offG; double m_dr = 68.0;
	std::vector<int> m_lxT; std::vector<float> m_lxTw; int m_lxNT = 0;   // lo columns as fixed taps (beam, weight) x m_lxNT
	void LoSum(const float* img, Img& out);              // out = sum over the cell of wz wx img (img: S x B native), rows of the lo grid in parallel
	std::vector<std::vector<float>> m_hs, m_hc, m_hE;   // native images [subframe][S][B]: u / gray (0 outside the coverage), coverage 0/1, edge weights
	std::vector<Img> m_loC;                              // lo coverage sum w v of the steered subframes (geometry only: cached with m_WP)
	std::vector<Img> m_loInv;                            // 1 / coverage of every subframe's lo cells (0: no coverage), cached with m_WP
	std::vector<std::vector<Img>> m_pG;                  // Gaussian pyramid of each subframe (built in parallel, one subframe per thread)
	std::vector<Img> m_pL;                               // Laplacian scratch of each subframe
	std::vector<std::vector<float>> m_pHx;               // 22.12f: horizontal pass of PyrReduce of each subframe
	std::vector<std::vector<float>> m_sN, m_sD, m_sM;    // 22.12f: per level num, den summed over the subframes in their order, mx = max
	double m_rt[10] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };   // 6 fuse fill, 7 fuse build (parallel per subframe), 8 fuse reconstruction
	double m_msRule = 0; int m_ruleUsed = 0; bool m_centerUsed = false; std::wstring m_ruleNote; double m_sgMean = 0;
	// lo grid (0.08 mm): per lo row / column - first native index, count, offset into the weights; up maps per native row / beam
	int m_loS = 0, m_loB = 0, m_loNz = 0, m_loNx = 0; double m_loDz = 0, m_loStep = 0;
	std::vector<int> m_lzA, m_lzN, m_lzO, m_lxA, m_lxN, m_lxO; std::vector<float> m_lzW, m_lxW; std::vector<double> m_lzS, m_lxS;
	std::vector<int> m_upI0, m_upJ0; std::vector<float> m_upTi, m_upTj;
	bool m_rEOk = false;                       // (unused since the one-pass rows; kept false by PrepMaps)
	std::vector<double> m_mapLat;              // |beam step| * lateral factor (mm per beam across the coverage edge) of each steered subframe
	std::vector<Img> m_loWt; std::vector<std::vector<Img>> m_WP; Img m_inv0; bool m_wpOk = false;   // weights on the lo grid and their pyramids
	std::vector<Img> m_loA; std::vector<std::vector<uint8_t>> m_loV;
	std::vector<float> m_base, m_mpix, m_nwAll;    // base: L of the weighted mean (pyramid_db) or its gray (sdk_pyramid); m, P_newest (newest target)
	Img m_F, m_fill, m_pyrT;
	std::vector<std::pair<int, std::vector<double>>> m_sgG; int m_sgHb = 0, m_sgWb = 0, m_sgN = 0;   // SDK motion detector state per angle
	// 22.12d motion compensation (state; the implementation is in AciCompound.cpp, section "22.12d")
	bool m_mcUsed = false, m_holdZero = false;
	double m_mcCorr = -1, m_mcSpeed = 0, m_mcDx = 0, m_mcDz = 0, m_msMc = 0, m_mcMean = 0, m_cycleMs = 0, m_mcDt = 0;
	double m_mcPar[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
	const std::vector<float>* m_gPrev = nullptr; bool m_gOv = false; double m_gChiOv = 0, m_gCloOv = 0;   // gate after the shift (GateUpdate)
	int m_mcClamp = 0;                                            // 23.12: lo cells raised by the 2.4 limit in the last compensated output
	void GateFill(std::vector<double>& m, const std::vector<char>& isNoise, double stepAbs);   // 22.12 gate_fill (GateUpdate, McGate)
	void GateSmooth(std::vector<double>& m);                      // Gaussian of the block map (GateUpdate, McGate)
	struct McEst { int key = 0; bool ok = false; double corr = 0, gdx = 0, gdz = 0, px[4] = { 0, 0, 0, 0 }, pz[4] = { 0, 0, 0, 0 }, dt = 0, s = 0; int nblk = 0;
		double tc = 0, ax[4] = { 0, 0, 0, 0 }, az[4] = { 0, 0, 0, 0 };     // tc - cycle centre, s; ax / az - acceleration (model coefficients, mm/s^2)
		int mode = 0; double rc = -1;                                  // 23.12: 1 - tracking, 2 - full search; rc - confirmation (full)
		bool latObs = true; double kx = 0, kz = 0; int ntpl = 0; };    // 24.12c: lateral observable, curvatures, templates used
	McEst m_estLast;                                              // 23.12: the last estimate if it was accepted (tracking + acceleration); ok = false - none
	McEst m_est;                                                  // estimate of the last subframe (status)
	McEst m_estGood;                                              // 23.12: the last accepted estimate (used by the compensated output)
	enum { kTrkNb = 3 };
	int m_trkNb = kTrkNb;                                         // 23.12: fallback steps 0..3 (0 - compensated, 3 - ordinary rule, 1-2 - blend)
	bool m_estThis = false;                                       // an estimate was made for the last subframe
	// 24.12c contact (contact.py) and entry (compound_trk.py run)
	std::vector<std::pair<int, unsigned>> m_conState;             // contact lines per angle key (hysteresis)
	int m_conN = kContactLines; double m_conMed = -999; bool m_conMeas = false, m_conProf = false; unsigned m_conMask = 0xFFFFu;
	void ContactUpdate(int key, const std::vector<float>& P, unsigned& lines);
	int m_trkRun = 0; bool m_trkRunV = false; double m_trkRunVx = 0, m_trkRunVz = 0; bool m_trkEngaged = false;
	bool m_latConfOk = false; double m_latConf[4] = { 0, 0, 0, 0 }; int m_latN = 0;   // lateral velocity of the last observable accepted estimate
	std::vector<float> m_mcLs;                                     // scratch: Steady output for the blend
	std::vector<float>* m_dbgSteady = nullptr; std::vector<float>* m_dbgMc = nullptr; std::vector<float>* m_dbgBase = nullptr;   // tests (SetBlendPartsOut)
	void TrkReset();                                              // run, engaged, lateral memory
	// motion grid 0.16 mm (overlaps as the 0.08 mm lo grid), its up maps, noise at the cell centres; 23.12: the 0.32 mm grid (2 x 2)
	int m_mgS = 0, m_mgB = 0, m_mgNz = 0, m_mgNx = 0; double m_mgDz = 0, m_mgStep = 0, m_mgZ0 = 0;
	std::vector<int> m_mzA, m_mzN, m_mzO, m_mxA, m_mxN, m_mxO; std::vector<double> m_mzW, m_mxW, m_mzS, m_mxS;
	std::vector<int> m_muI0, m_muJ0; std::vector<double> m_muTi, m_muTj; std::vector<double> m_mgNoise;
	int m_mg2Nz = 0, m_mg2Nx = 0; std::vector<int> m_mu2I0, m_mu2J0; std::vector<double> m_mu2Ti, m_mu2Tj;
	std::vector<int> m_mgBz, m_mgBx;                              // 23.12: block (2 mm gate grid of 0 deg) of every motion cell row / column
	void McGridPrep(int S, int B, double dz, double step, double z0);
	void McPrepSlot(Slot& s);                                     // 23.12: motion grid images (area mean on the own grid, then the geometry)
	void McEstimate(const Slot& s, long long t, McEst& e);        // 23.12: tracking / full search + confirmation, e.ok - accepted
	void McGate(const Slot& s);                                   // 23.12: motion gate on the motion grid (fallback, m_trkNb > 0) -> m_gM
	void McMoved2(const Slot& s, const double* Kx, const double* Kz, double rx, double rz, bool ramp, std::vector<double>& o) const;   // b2h moved (0.32 mm)
	void McModeChanged();
	bool CalcMc(const std::vector<const Slot*>& sl, int newest, std::vector<float>& L, std::vector<uint8_t>* n, std::wstring* why);
	std::vector<float> m_mcLr;                                     // 23.12: output of the ordinary rule for the blend (unused since 24.12)
	std::vector<float> m_mcLast; bool m_mcLastOk = false;          // 24.12: the last compensated L (one transition output after a loss)
	std::vector<float> m_mcW; std::vector<uint8_t> m_mcV;          // scratch: warped subframe and its coverage (prep)
	std::vector<Img> m_mcLoU, m_mcLoV, m_mcLoW;                    // lo sums of u / gray (on the coverage), coverage, weights
	// 22.12e Intake / Output
	bool m_intakeOk = false; int m_newestKey = 0; long long m_intakes = 0;
	double m_msIntake = 0, m_msOutput = 0;
	std::chrono::steady_clock::time_point m_tIntake0;
};
extern double g_aciCompTestDelayMs;     // 22.12e: tests only (tools\compound_load): extra time of every compound output, ms (0 in the program)
