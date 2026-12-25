// Build 16 ride recorder (see Recorder.h). Everything here runs on the game's main thread except the file writing,
// which gets its own copy of the frames and runs on a short-lived thread so a save doesn't stall the game.

#include "Recorder.h"

#include "REX/W32/OLE32.h"
#include "REX/W32/SHELL32.h"

#include <cmath>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <thread>
#include <vector>

namespace Recorder
{
	namespace
	{
		constexpr std::size_t kCapacity = 3600;  // frames kept: 10 s at 360 fps, 15 s at 240, 30 s at 120
		constexpr const char* kPointNames[7] = { "pelvis", "chest", "head", "left hand", "right hand", "left foot", "right foot" };

		struct Pending
		{
			bool          on{ false };
			double        from{ 0.0 }, to{ 0.0 };
			std::uint32_t frame{ 0 };
			std::string   reason;
		};

		Config               g_cfg;
		std::vector<Sample>  g_buf(kCapacity);
		std::size_t          g_head{ 0 };   // next slot to write
		std::size_t          g_count{ 0 };
		Sample               g_prev{};
		bool                 g_havePrev{ false };
		Pending              g_pending;
		int                  g_autoSaves{ 0 };
		double               g_lastAuto{ -1e9 };
		int                  g_fileNo{ 0 };
		std::filesystem::path g_folder;

		std::filesystem::path Folder()
		{
			if (!g_folder.empty()) {
				return g_folder;
			}
			wchar_t*   known{ nullptr };
			const auto hr = REX::W32::SHGetKnownFolderPath(REX::W32::FOLDERID_Documents, REX::W32::KF_FLAG_DEFAULT, nullptr, &known);
			if (hr == 0 && known) {
				g_folder = std::filesystem::path(known) / "My Games" / std::filesystem::path(F4SE::GetSaveFolderName()) / "F4SE";
			}
			if (known) {
				REX::W32::CoTaskMemFree(known);
			}
			return g_folder;
		}

		const P3* Points(const Sample& a_s, int a_i)
		{
			const P3* p[7] = { &a_s.pelvis, &a_s.chest, &a_s.head, &a_s.lHand, &a_s.rHand, &a_s.lFoot, &a_s.rFoot };
			return p[a_i];
		}

		float Dist(const P3& a, const P3& b)
		{
			return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z));
		}

		// frames with a_from <= t <= a_to, oldest first
		std::vector<Sample> Window(double a_from, double a_to)
		{
			std::vector<Sample> out;
			out.reserve(g_count);
			for (std::size_t k = 0; k < g_count; ++k) {
				const auto& s = g_buf[(g_head + kCapacity - g_count + k) % kCapacity];
				if (s.t >= a_from && s.t <= a_to) {
					out.push_back(s);
				}
			}
			return out;
		}

		void P(std::string& a_out, const P3& a_p)
		{
			a_out += std::format(",{:.2f},{:.2f},{:.2f}", a_p.x, a_p.y, a_p.z);
		}

		void WriteFile(std::vector<Sample> a_frames, std::filesystem::path a_path, std::string a_reason, std::uint32_t a_mark, std::string a_header)
		{
			std::string out;
			out.reserve(a_frames.size() * 700 + 2048);
			out += "# Motorcycle ride recorder (build 16). Positions: game units in the bike's model frame (+X the bike's left, +Y backwards: the front is -Y, +Z up), as drawn.\n";
			out += std::format("# reason: {}\n", a_reason);
			out += std::format("# marked frame: {} (column 'mark' = 1)\n", a_mark);
			out += a_header;
			out += "frame,t_ms,mark,since_mount,dt_ms,wall_ms,valid,speed_kmh,accel,throttle,brake,steer_in,steer_deg,roll,pitch,lean_target,yaw_rate,wheels,wheels_near,comp_f_cm,comp_r_cm,airborne";
			for (const char* n : { "pelvis", "chest", "head", "lhand", "rhand", "lfoot", "rfoot", "lgrip", "rgrip", "player", "root", "camera" }) {
				out += std::format(",{0}_x,{0}_y,{0}_z", n);
			}
			out += ",weight,m_lean,m_lift_cm,m_roll,speed_lean,arm_short_l,arm_short_r,leg_short_l,leg_short_r,changed_after_write,points,cc_state,fall_time,cc_flags,inserting,got_off,jump,jump_point\n";
			const double t0 = a_frames.empty() ? 0.0 : a_frames.back().t;
			double tMark = t0;
			for (const auto& s : a_frames) {
				if (s.frame == a_mark) {
					tMark = s.t;
				}
			}
			for (const auto& s : a_frames) {
				out += std::format("{},{:.1f},{},{:.3f},{:.2f},{:.2f},{},{:.2f},{:.2f},{:.2f},{:.2f},{:.2f},{:.2f},{:.2f},{:.2f},{:.2f},{:.1f},{},{},{:.2f},{:.2f},{:.2f}",
					s.frame, (s.t - tMark) * 1000.0, s.frame == a_mark ? 1 : 0, s.sinceMount, s.dt * 1000.0f, s.wallDt * 1000.0f, s.valid ? 1 : 0,
					s.speedKmh, s.accel, s.throttle, s.brake, s.steerIn, s.steerDeg, s.roll, s.pitch, s.leanTarget, s.yawRate,
					static_cast<int>(s.wheels), static_cast<int>(s.wheelsNear), s.compF * 100.0f, s.compR * 100.0f, s.airborne);
				for (const P3* p : { &s.pelvis, &s.chest, &s.head, &s.lHand, &s.rHand, &s.lFoot, &s.rFoot, &s.lGrip, &s.rGrip, &s.playerPos, &s.actorRoot, &s.camera }) {
					P(out, *p);
				}
				out += std::format(",{:.3f},{:.2f},{:.2f},{:.2f},{:.2f},{:.2f},{:.2f},{:.2f},{:.2f},{},{},{},{:.3f},0x{:X},{},{},{:.2f},{}\n",
					s.weight, s.mLean, s.mLift * 100.0f, s.mRoll, s.speedLean, s.armShortL, s.armShortR, s.legShortL, s.legShortR,
					s.changedAfterWrite, s.points[0] ? s.points : "-", s.ccState, s.fallTime, s.ccFlags, s.inserting ? 1 : 0, s.gotOff ? 1 : 0, s.jump,
					s.jumpPoint >= 0 ? kPointNames[s.jumpPoint] : "-");
			}
			std::error_code ec;
			std::filesystem::create_directories(a_path.parent_path(), ec);
			std::ofstream f(a_path, std::ios::binary | std::ios::trunc);
			if (f) {
				f.write(out.data(), static_cast<std::streamsize>(out.size()));
			}
			if (f) {
				REX::INFO("ride recorder: wrote {} frames ({:.1f} s) to {}", a_frames.size(),
					a_frames.size() > 1 ? a_frames.back().t - a_frames.front().t : 0.0, a_path.filename().string());
			} else {
				REX::WARN("ride recorder: could not write {}", a_path.string());
			}
		}

		// copies the frames and writes them on their own thread
		int Save(double a_from, double a_to, const std::string& a_reason, std::uint32_t a_mark, const char* a_tag)
		{
			auto frames = Window(a_from, a_to);
			if (frames.empty()) {
				return 0;
			}
			const auto folder = Folder();
			if (folder.empty()) {
				REX::WARN("ride recorder: no Documents folder found; nothing saved");
				return 0;
			}
			std::time_t now = std::time(nullptr);
			std::tm     lt{};
			localtime_s(&lt, &now);
			const auto name = std::format("Roadworthy_ride_{:04}{:02}{:02}_{:02}{:02}{:02}_{}_{}.csv", lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday,
				lt.tm_hour, lt.tm_min, lt.tm_sec, ++g_fileNo, a_tag);
			const int n = static_cast<int>(frames.size());
			std::thread(WriteFile, std::move(frames), folder / name, a_reason, a_mark, g_cfg.header).detach();
			return n;
		}
	}

	void Configure(const Config& a_cfg)
	{
		g_cfg = a_cfg;
	}

	void Clear()
	{
		if (g_pending.on) {  // an automatic save still waiting for its "after" second: write what there is
			g_pending.on = false;
			Save(g_pending.from, g_pending.to, g_pending.reason, g_pending.frame, "auto");
		}
		g_head = g_count = 0;
		g_havePrev = false;
	}

	void Push(const Sample& a_sample)
	{
		if (!g_cfg.enabled) {
			return;
		}
		Sample s = a_sample;
		// how far each body point moved relative to the bike since the previous frame
		if (g_havePrev && s.valid && g_prev.valid) {
			for (int i = 0; i < 7; ++i) {
				const float d = Dist(*Points(s, i), *Points(g_prev, i));
				if (d > s.jump) {
					s.jump = d;
					s.jumpPoint = static_cast<std::int8_t>(i);
				}
			}
		}
		g_buf[g_head] = s;
		g_head = (g_head + 1) % kCapacity;
		g_count = std::min(g_count + 1, kCapacity);

		// automatic save: a body point jumped. Not right after getting on (she's being put on the seat), not while a
		// core goes in (the hand moves on purpose), not across a hitch (a long frame moves things a lot), not once she got off.
		// Build 112: nor the frame after a long one. A sample holds the frame drawn before it, so after a long gap it holds the last
		// frame drawn in the gap, and the next sample is compared with that: while the game is paused for the Pip-Boy her pose isn't
		// written, and after a change of apparel the game had put its own standing Pip-Boy pose on her (build 111 Test 1, unseen)
		// Build 184: nor while she gets on or off, a movement since build 179 (it lasts longer than the second kept clear above)
		const bool calm = s.sinceMount > 1.0f && !s.inserting && !g_prev.inserting && !s.moving && !g_prev.moving && s.wallDt < 0.1f && g_prev.wallDt < 0.1f && s.dt < 0.1f &&
						  !s.gotOff;
		if (g_cfg.autoSave && g_havePrev && calm && s.jump > g_cfg.jumpUnits && !g_pending.on && g_autoSaves < g_cfg.maxAuto &&
			s.t - g_lastAuto >= g_cfg.gapSec) {
			++g_autoSaves;
			g_lastAuto = s.t;
			g_pending.on = true;
			g_pending.from = s.t - g_cfg.beforeSec;
			g_pending.to = s.t + g_cfg.afterSec;
			g_pending.frame = s.frame;
			g_pending.reason = std::format("automatic: {} moved {:.1f} units relative to the bike in one frame ({:.1f} ms) at {:.1f} km/h, frame {}",
				kPointNames[s.jumpPoint], s.jump, s.wallDt * 1000.0f, s.speedKmh, s.frame);
			REX::INFO("ride recorder: {}; saving {:.0f} s before and {:.0f} s after (automatic save {} of {})", g_pending.reason, g_cfg.beforeSec,
				g_cfg.afterSec, g_autoSaves, g_cfg.maxAuto);
			RE::SendHUDMessage::ShowHUDMessage("Moto recorder: odd frame saved", nullptr, false, false);
		}
		g_prev = s;
		g_havePrev = true;
		Tick(s.t);
	}

	void Tick(double a_now)
	{
		if (g_pending.on && a_now >= g_pending.to) {
			g_pending.on = false;
			Save(g_pending.from, g_pending.to, g_pending.reason, g_pending.frame, "auto");
		}
	}

	int SaveLast(double a_now)
	{
		if (!g_cfg.enabled) {
			return 0;
		}
		const std::uint32_t mark = g_count ? g_buf[(g_head + kCapacity - 1) % kCapacity].frame : 0;
		return Save(a_now - g_cfg.keySec, a_now, std::format("key: the last {:.0f} s", g_cfg.keySec), mark, "key");
	}
}
