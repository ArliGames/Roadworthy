#include "MapMarker.h"

#include "Holotape.h"

#include <array>
#include <cfloat>
#include <cmath>
#include <filesystem>
#include <string>

// Build 110. What the game does, as read (PROGRESS.md, "Way C researched"):
//  - PipboyMapMenu::UpdateData (AD8710, ID 2224074; slot 2 of the sub-menu's vtable, called by PipboySubMenu::ProcessEvent and by
//    the menu's refresh of all its pages, AE6A30, before the movie reads the data with "InvalidateData") fills DataObj.WorldMapMarkers,
//    or LocalMapMarkers when CurrentTab is 1, through AD8D30 (CurrentTab is the current Pip-Boy page's own tab: 1 is the local map on
//    the map page, and also the Apparel tab of the Items page, where the game fills the local list too): the array is emptied, then the locations, her arrow, her own marker and the power armor's are pushed. Each
//    entry is a plain object: arrayIndex, name, type, x, y, heightState (AD9F60).
//  - The movie (Pipboy_MapPage.swf, MapHolder) takes that array, removes all its marker clips and makes one of MarkerTypesA[type] for
//    each entry. Type 87 is PowerArmorLocMarker, which CanActivateMarker refuses (no fast travel, no Fast Travel button).
//  - The power armor's place (B58340, B58420): the reference's position, TESWorldSpace::AdjustMapMarkerCoord on the world map always,
//    on the local map unless the worldspace's flag 0x40; heightState 1 (level), 2 (above) or 3 (below) against her last position's
//    height (PipboyMapData's playerLastWorldPosition / playerLastLocationPosition), with the game's setting at ID 1369030 (250).
namespace MapMarker
{
	namespace
	{
		using UpdateDataFn = void (*)(RE::PipboyMapMenu*);
		UpdateDataFn g_originalUpdateData{ nullptr };
		RE::TESObjectREFR* (*g_bike)(){ nullptr };

		constexpr std::uint32_t kPowerArmorType = 87;  // MarkerTypesA[87] = PowerArmorLocMarker
		// The entry's arrayIndex. The game's are its PipboyValues' ids, given from a counter that starts at 0; uint.MAX_VALUE is the
		// movie's "none". The movie keeps a selection by it across updates and hands it to the game's RefreshMapMarkers when the
		// marker is selected, which looks for a location marker of that id and finds none, as for the power armor's.
		constexpr std::uint32_t kBikeIndex = 0xFFFFFFFE;
		constexpr const char*   kName = "Motorcycle";

		RE::TESWorldSpace* WorldspaceOf(RE::TESObjectREFR* a_ref)  // TESObjectREFR::GetWorldspace, as B58340 asks it
		{
			using fn_t = RE::TESWorldSpace* (*)(RE::TESObjectREFR*);
			static REL::Relocation<fn_t> fn{ REL::ID(2201167) };
			return fn(a_ref);
		}

		RE::TESWorldSpace* WorldMapsWorldspace()  // 835B90: the worldspace the Pip-Boy's world map shows
		{
			using fn_t = RE::TESWorldSpace* (*)();
			static REL::Relocation<fn_t> fn{ REL::ID(2214960) };
			return fn();
		}

		RE::TESWorldSpace* Topmost(RE::TESWorldSpace* a_ws)  // as 835B90 walks up (574410 = parentWorld)
		{
			for (int i = 0; a_ws && a_ws->parentWorld && i < 16; ++i) {
				a_ws = a_ws->parentWorld;
			}
			return a_ws;
		}

		bool Number(const Scaleform::GFx::Value& a_obj, const char* a_name, double& a_out)
		{
			Scaleform::GFx::Value v;
			if (!a_obj.GetMember(a_name, &v)) {
				return false;
			}
			if (v.IsNumber()) {
				a_out = v.GetNumber();
				return true;
			}
			return false;
		}

		bool Corner(const Scaleform::GFx::Value& a_data, const char* a_name, double& a_x, double& a_y)
		{
			Scaleform::GFx::Value c;
			return a_data.GetMember(a_name, &c) && c.IsObject() && Number(c, "x", a_x) && Number(c, "y", a_y);
		}

		// on the local map only where the map is: the same test as the movie's placing (LocalMapHolder.ConvertWorldToLocalMarkerPosition
		// measures from the north-west corner along the two sides)
		bool OnLocalMap(const Scaleform::GFx::Value& a_data, float a_x, float a_y, std::string& a_why)
		{
			double nwx, nwy, nex, ney, swx, swy;
			if (!Corner(a_data, "LocalMapNWCorner", nwx, nwy) || !Corner(a_data, "LocalMapNECorner", nex, ney) ||
				!Corner(a_data, "LocalMapSWCorner", swx, swy)) {
				a_why = "the local map's corners not found";
				return false;
			}
			const double rx = nex - nwx, ry = ney - nwy, dx = swx - nwx, dy = swy - nwy;
			const double rr = rx * rx + ry * ry, dd = dx * dx + dy * dy;
			if (rr <= 0.0 || dd <= 0.0) {
				a_why = "the local map has no size";
				return false;
			}
			const double px = a_x - nwx, py = a_y - nwy;
			const double u = (px * rx + py * ry) / rr, v = (px * dx + py * dy) / dd;
			if (u < 0.0 || u > 1.0 || v < 0.0 || v > 1.0) {
				a_why = std::format("outside the local map (at {:.2f}, {:.2f} of it)", u, v);
				return false;
			}
			return true;
		}

		// Build 114: the Pip-Boy's pages as the data's CurrentPage numbers them (PipboyMenu.swf LoadCurrentPage); kNoPage: not read
		constexpr std::uint32_t kMapPage = 3;
		constexpr std::uint32_t kNoPage = 0xFFFFFFFF;
		const char* PageName(std::uint32_t a_page)
		{
			constexpr const char* names[] = { "STAT", "INV", "DATA", "MAP", "RADIO" };
			return a_page < std::size(names) ? names[a_page] : "?";
		}

		struct Logged
		{
			int         local{ -1 };
			std::uint32_t page{ kNoPage };
			bool        shown{ false };
			std::string why;
			float       x{ 0 }, y{ 0 };
			std::uint32_t height{ 0 };
		};
		Logged g_logged;

		// a_page, a_tab: the Pip-Boy's page and that page's own tab (CurrentPage, CurrentTab). The game fills the local map's list
		// whenever the tab is 1, on any page (INV's tab 1 is Apparel): off the map page the line says so (build 114; up to build 113
		// it said "on the local map" there too, build 111 Test 1)
		void Log(bool a_local, std::uint32_t a_page, std::uint32_t a_tab, bool a_shown, const std::string& a_why, float a_x, float a_y,
			std::uint32_t a_height, std::uint32_t a_count)
		{
			auto& l = g_logged;
			const bool moved = std::abs(a_x - l.x) > 64.0f || std::abs(a_y - l.y) > 64.0f;
			if (l.local == static_cast<int>(a_local) && l.page == a_page && l.shown == a_shown && l.why == a_why &&
				(!a_shown || (!moved && l.height == a_height))) {
				return;
			}
			l = { static_cast<int>(a_local), a_page, a_shown, a_why, a_x, a_y, a_height };
			const char*       map = a_local ? "local map" : "world map";
			const std::string off = a_page == kMapPage || a_page == kNoPage ?
			                            std::string() :
			                            std::format(" (the Pip-Boy on its {} page, tab {}: the game fills the {}'s list there too)", PageName(a_page), a_tab, map);
			if (a_shown) {
				REX::INFO("map marker: the bike {} the {}{} at ({:.0f}, {:.0f}), height {} (1 level, 2 above, 3 below, 0 not known); the game's list had {} entries",
					off.empty() ? "on" : "added to the list of", map, off, a_x, a_y, a_height, a_count);
			} else {
				REX::INFO("map marker: the bike not on the {}{}: {}", map, off, a_why);
			}
		}

		void AddBike(const Scaleform::GFx::Value& a_data)
		{
			if (!a_data.IsObject()) {
				return;
			}
			Scaleform::GFx::Value tab, pageValue;
			const bool local = a_data.GetMember("CurrentTab", &tab) && tab.IsUInt() && tab.GetUInt() == 1;  // as UpdateData decides
			const std::uint32_t tabNo = tab.IsUInt() ? tab.GetUInt() : kNoPage;
			const std::uint32_t page = a_data.GetMember("CurrentPage", &pageValue) && pageValue.IsUInt() ? pageValue.GetUInt() : kNoPage;  // build 114: for the log
			Scaleform::GFx::Value list;
			if (!a_data.GetMember(local ? "LocalMapMarkers" : "WorldMapMarkers", &list) || !list.IsArray()) {
				return;
			}
			const auto count = list.GetArraySize();

			if (!Holotape::OnMap()) {  // build 138: the list is the movie's and new each time, so leaving the bike out is all there is to it
				Log(local, page, tabNo, false, "the tape's Map Marker is off", 0, 0, 0, count);
				return;
			}
			const auto bike = g_bike ? g_bike() : nullptr;
			if (!bike) {
				Log(local, page, tabNo, false, "there is no bike (or it is disabled)", 0, 0, 0, count);
				return;
			}
			const auto ws = WorldspaceOf(bike);
			if (!ws) {
				Log(local, page, tabNo, false, "the bike is not outside in a worldspace", 0, 0, 0, count);
				return;
			}
			const auto bikeMap = Topmost(ws);
			if (local) {
				const auto player = RE::PlayerCharacter::GetSingleton();
				const auto herWs = player ? WorldspaceOf(player) : nullptr;
				if (!herWs) {
					Log(local, page, tabNo, false, "she is inside", 0, 0, 0, count);
					return;
				}
				if (Topmost(herWs) != bikeMap) {
					Log(local, page, tabNo, false, std::format("the bike is in another worldspace ({:08X})", bikeMap ? bikeMap->GetFormID() : 0), 0, 0, 0, count);
					return;
				}
			} else if (bikeMap != WorldMapsWorldspace()) {
				Log(local, page, tabNo, false, std::format("the bike's worldspace ({:08X}) is not the map's", bikeMap ? bikeMap->GetFormID() : 0), 0, 0, 0, count);
				return;
			}

			RE::NiPoint3 at = bike->data.location;
			if (!local || (static_cast<std::uint8_t>(ws->flags) & 0x40) == 0) {
				ws->AdjustMapMarkerCoord(&at, false);
			}
			std::string why;
			if (local && !OnLocalMap(a_data, at.x, at.y, why)) {
				Log(local, page, tabNo, false, why, at.x, at.y, 0, count);
				return;
			}
			std::uint32_t height = 0;
			if (const auto pipboy = RE::PipboyDataManager::GetSingleton()) {
				const auto& map = pipboy->mapData;
				const float herZ = local ? map.playerLastLocationPosition.z : map.playerLastWorldPosition.z;
				static REL::Relocation<float*> threshold{ REL::ID(1369030) };
				if (herZ != FLT_MAX) {
					const float d = at.z - herZ;
					height = d <= *threshold ? (d < -*threshold ? 3u : 1u) : 2u;
				}
			}

			const auto movie = list.GetMovie();
			if (!movie) {
				return;
			}
			Scaleform::GFx::Value entry;
			movie->CreateObject(&entry);
			if (!entry.IsObject()) {
				Log(local, page, tabNo, false, "the movie made no object for the entry", at.x, at.y, height, count);
				return;
			}
			entry.SetMember("arrayIndex", Scaleform::GFx::Value(kBikeIndex));
			entry.SetMember("name", Scaleform::GFx::Value(kName));
			entry.SetMember("type", Scaleform::GFx::Value(kPowerArmorType));
			entry.SetMember("x", Scaleform::GFx::Value(static_cast<double>(at.x)));
			entry.SetMember("y", Scaleform::GFx::Value(static_cast<double>(at.y)));
			if (height) {
				entry.SetMember("heightState", Scaleform::GFx::Value(height));
			}
			if (!list.PushBack(entry)) {
				Log(local, page, tabNo, false, "the list took no new entry", at.x, at.y, height, count);
				return;
			}
			Log(local, page, tabNo, true, {}, at.x, at.y, height, count);
		}

		// ------------------------------------------------------------------ build 111: Arli's picture on the bike's icon
		//  - The image loader: the game's BSScaleformExternalTexture (as PipboyMapMenu's world map picture, terminals' pictures):
		//    LoadTextureByPath (ID 2316549), the texture named, SetTexture (1B1DE60, ID 2287494) mounts it in BSScaleformImageLoader
		//    under the texture's name (1B1DF90); a movie's Loader reads it as img://<name>.
		//  - The two moments the movie makes its icons (MapHolder.CreateMarkers): in onPipboyChangeEvent, once the map picture is
		//    loaded; the page and its two map holders listen on the stage for 'PipboyChangeEvent', which the Pip-Boy movie sends
		//    there with all new data (PipboyChangeEvent.DispatchEvent), whichever way the game hands it over (PipboySubMenu::
		//    ProcessEvent; AE6A30, the menu's refresh of all its pages, called from PipboyMenu::Call as the world and local maps are
		//    switched and from its ProcessMessage). And in TextureMapHolder.onMapLoadComplete (asynchronous), which then sends
		//    'MapHolder::map_loaded' (bubbling up to the stage).
		//  - Build 113: the plugin listens on the stage for both, after the game's own listeners, set up once per Pip-Boy movie as
		//    the game sets up the menu's code object (PipboyMenu's MapCodeObjectFunctions, vtable slot 2: the movie loaded and the
		//    menu's root clip, menuObj, set; 1B197E0, RegisterCodeObject). Build 111 hooked PipboySubMenu::ProcessEvent and the
		//    page's RegisterMap instead, which missed the switch between the world and local maps (build 112 Test 1).
		//  - The icon: PowerArmorLocMarker > MarkerBase_mc (frames Level / Above / Below): the drawing is its child 0 (depth 1), the
		//    up/down arrows depth 2.
		constexpr const char*   kPictureFile = "Textures\\Roadworthy\\MapMarker.dds";
		constexpr const char*   kPictureName = "RoadworthyMapMarker";  // the texture's name, which the loader keys it by
		constexpr const char*   kPictureUrl = "img://RoadworthyMapMarker";
		constexpr const char*   kIconName = "RoadworthyIcon";  // the Loader's name in MarkerBase_mc: there once the icon is dressed
		constexpr const char*   kMapLoaded = "MapHolder::map_loaded";
		constexpr const char*   kNewData = "PipboyChangeEvent";  // PipboyChangeEvent.PIPBOY_CHANGE_EVENT
		// Arli's picture: 128 x 128 pixels, its opaque part x 3..124 and y 26..100 (make_marker_dds.py prints it), so its middle at
		// (64, 63.5). Shown 24 map units wide (the game's location icons are about 19 to 21 units, the power armor's 17.5 x 19).
		constexpr double kScale = 24.0 / 122.0;
		constexpr double kMiddleX = 64.0;
		constexpr double kMiddleY = 63.5;

		bool g_pictureMounted = false;

		enum class Heard : std::uintptr_t
		{
			kMapLoaded = 1,      // a map holder's picture loaded: its icons were just made
			kPictureLoaded = 2,  // Arli's picture loaded into a bike icon
			kPictureFailed = 3   // it didn't: the power armor's drawing shown again
		};

		class Listener : public Scaleform::GFx::FunctionHandler
		{
		public:
			void Call(const Params& a_params) override;
		};
		Listener* g_listener{ nullptr };  // made once and never let go (the movies' functions hold references to it as well)

		// the game's new data on the Pip-Boy's stage; its functions' user data is the menu's map sub-menu (PipboyMenu+0x1C0), which
		// lives as long as the movie whose stage they are on
		class NewDataListener : public Scaleform::GFx::FunctionHandler
		{
		public:
			void Call(const Params& a_params) override;
		};
		NewDataListener* g_newData{ nullptr };  // as g_listener

		Scaleform::GFx::Value Member(const Scaleform::GFx::Value& a_obj, const char* a_name)
		{
			Scaleform::GFx::Value v;
			if (a_obj.IsObject()) {
				a_obj.GetMember(a_name, &v);
			}
			return v;
		}

		std::string Text(const Scaleform::GFx::Value& a_v)
		{
			return a_v.IsString() ? std::string(a_v.GetString()) : std::string("?");
		}

		bool IsBikeEntry(const Scaleform::GFx::Value& a_entry)
		{
			const auto v = Member(a_entry, "arrayIndex");
			if (v.IsUInt()) {
				return v.GetUInt() == kBikeIndex;
			}
			if (v.IsInt()) {
				return static_cast<std::uint32_t>(v.GetInt()) == kBikeIndex;
			}
			return v.IsNumber() && v.GetNumber() == static_cast<double>(kBikeIndex);
		}

		int g_oddLogged = 0;
		void Odd(const std::string& a_what)
		{
			if (g_oddLogged < 8) {
				++g_oddLogged;
				REX::WARN("map marker: {}; the bike's icon keeps the power armor's drawing", a_what);
			}
		}

		// the bike's icon in this map holder given Arli's picture, if it is made and not given it yet
		void Dress(Scaleform::GFx::Value& a_holder, const char* a_when)
		{
			if (!g_pictureMounted || !g_listener || !a_holder.IsDisplayObject()) {
				return;
			}
			const auto list = Member(a_holder, "markerArray");
			if (!list.IsArray()) {
				return;
			}
			Scaleform::GFx::Value entry;
			bool found = false;
			for (auto i = list.GetArraySize(); i-- > 0;) {
				if (list.GetElement(i, &entry) && entry.IsObject() && IsBikeEntry(entry)) {
					found = true;
					break;
				}
			}
			if (!found) {
				return;
			}
			const auto clip = Member(entry, "clip");
			if (!clip.IsDisplayObject()) {
				return;  // not made yet (the map picture isn't loaded): the other moment comes
			}
			auto base = Member(clip, "MarkerBase_mc");
			if (!base.IsDisplayObject()) {
				Odd("the icon has no MarkerBase_mc (another map page?)");
				return;
			}
			Scaleform::GFx::Value done;
			const Scaleform::GFx::Value iconName(kIconName);
			base.Invoke("getChildByName", &done, &iconName, 1);
			if (done.IsDisplayObject()) {
				return;  // given already
			}
			const auto movie = a_holder.GetMovie();
			if (!movie) {
				return;
			}
			Scaleform::GFx::Value loader, request;
			const Scaleform::GFx::Value url(kPictureUrl);
			movie->CreateObject(&loader, "flash.display.Loader");
			movie->CreateObject(&request, "flash.net.URLRequest", &url, 1);
			if (!loader.IsDisplayObject() || !request.IsObject()) {
				Odd("the movie made no Loader or URLRequest");
				return;
			}
			Scaleform::GFx::Value drawing;
			const Scaleform::GFx::Value first(static_cast<std::int32_t>(0));
			if (base.Invoke("getChildAt", &drawing, &first, 1) && drawing.IsDisplayObject()) {
				drawing.SetMember("visible", Scaleform::GFx::Value(false));
			}
			loader.SetMember("name", iconName);
			loader.SetMember("scaleX", Scaleform::GFx::Value(kScale));
			loader.SetMember("scaleY", Scaleform::GFx::Value(kScale));
			loader.SetMember("x", Scaleform::GFx::Value(-kMiddleX * kScale));
			loader.SetMember("y", Scaleform::GFx::Value(-kMiddleY * kScale));
			const auto info = Member(loader, "contentLoaderInfo");
			if (info.IsObject()) {
				Scaleform::GFx::Value loaded, failed;
				movie->CreateFunction(&loaded, g_listener, reinterpret_cast<void*>(Heard::kPictureLoaded));
				movie->CreateFunction(&failed, g_listener, reinterpret_cast<void*>(Heard::kPictureFailed));
				const std::array<Scaleform::GFx::Value, 2> onLoaded{ Scaleform::GFx::Value("complete"), loaded };
				const std::array<Scaleform::GFx::Value, 2> onFailed{ Scaleform::GFx::Value("ioError"), failed };
				auto infoObj = info;
				infoObj.Invoke("addEventListener", nullptr, onLoaded.data(), onLoaded.size());
				infoObj.Invoke("addEventListener", nullptr, onFailed.data(), onFailed.size());
			}
			loader.Invoke("load", nullptr, &request, 1);
			base.Invoke("addChild", nullptr, &loader, 1);
			REX::INFO("map marker: the bike's icon on the {} given Arli's picture ({})", Text(Member(a_holder, "name")), a_when);
		}

		void DressPage(const Scaleform::GFx::Value& a_page, const char* a_when)
		{
			if (!a_page.IsDisplayObject()) {
				return;
			}
			for (const auto name : { "WorldMapHolder_mc", "LocalMapHolder_mc" }) {
				auto holder = Member(a_page, name);
				Dress(holder, a_when);
			}
		}

		void Listener::Call(const Params& a_params)
		{
			if (a_params.argCount < 1 || !a_params.args) {
				return;
			}
			const auto target = Member(a_params.args[0], "target");
			switch (static_cast<Heard>(reinterpret_cast<std::uintptr_t>(a_params.userData))) {
			case Heard::kMapLoaded:
				{
					auto holder = target;
					Dress(holder, "after its map picture loaded");
				}
				break;
			case Heard::kPictureLoaded:
				{
					auto content = Member(target, "content");
					if (content.IsDisplayObject()) {
						content.SetMember("smoothing", Scaleform::GFx::Value(true));  // drawn smoothly at the map's sizes
						static int logged = 0;
						if (logged < 4) {
							++logged;
							const auto w = Member(content, "width"), h = Member(content, "height"), s = Member(content, "smoothing");
							REX::INFO("map marker: Arli's picture loaded into the icon ({} x {} pixels, smoothing {})",
								w.IsNumber() ? w.GetNumber() : -1.0, h.IsNumber() ? h.GetNumber() : -1.0,
								s.IsBoolean() ? (s.GetBoolean() ? "on" : "off") : "?");
						}
					} else {
						Odd("the picture loaded with no content");
					}
				}
				break;
			case Heard::kPictureFailed:
				{
					// the power armor's drawing shown again, so the bike isn't without an icon
					auto base = Member(Member(target, "loader"), "parent");
					Scaleform::GFx::Value drawing;
					const Scaleform::GFx::Value first(static_cast<std::int32_t>(0));
					if (base.IsDisplayObject() && base.Invoke("getChildAt", &drawing, &first, 1) && drawing.IsDisplayObject()) {
						drawing.SetMember("visible", Scaleform::GFx::Value(true));
					}
					Odd(std::format("Arli's picture didn't load ({})", kPictureUrl));
				}
				break;
			}
		}

		// the page has read the game's new data, and its map holders have made their icons again (if their map pictures are loaded)
		void NewDataListener::Call(const Params& a_params)
		{
			if (const auto map = static_cast<RE::PipboyMapMenu*>(a_params.userData)) {
				DressPage(map->mapPageObj, "after the game's new data");  // the map page, while there is one (RegisterMap to UnregisterMap)
			}
		}

		// a Pip-Boy movie is set up: listen on its stage for both moments the map makes its icons (once per movie)
		void Listen(RE::PipboyMenu* a_menu)
		{
			if (!g_pictureMounted || !g_listener || !g_newData || !a_menu) {
				return;
			}
			auto       stage = Member(a_menu->menuObj, "stage");
			const auto movie = a_menu->menuObj.GetMovie();
			if (!stage.IsObject() || !movie) {
				Odd("the Pip-Boy's movie has no stage yet");
				return;
			}
			Scaleform::GFx::Value loaded, newData;
			movie->CreateFunction(&loaded, g_listener, reinterpret_cast<void*>(Heard::kMapLoaded));
			movie->CreateFunction(&newData, g_newData, &a_menu->mapMenuObj);
			// a map picture loaded and its holder made its icons: 'MapHolder::map_loaded' bubbles up to the stage
			const std::array<Scaleform::GFx::Value, 2> onLoaded{ Scaleform::GFx::Value(kMapLoaded), loaded };
			// the game's new data, after the page's and the holders' own listeners (they are at priority 0)
			const std::array<Scaleform::GFx::Value, 4> onNewData{ Scaleform::GFx::Value(kNewData), newData, Scaleform::GFx::Value(false),
				Scaleform::GFx::Value(static_cast<std::int32_t>(-1)) };
			const bool a = stage.Invoke("addEventListener", nullptr, onLoaded.data(), onLoaded.size());
			const bool b = stage.Invoke("addEventListener", nullptr, onNewData.data(), onNewData.size());
			REX::INFO("map marker: the Pip-Boy's movie set up; listening on its stage for a map picture loading ({}) and for the game's "
					  "new data ({})",
				a ? "yes" : "NOT taken", b ? "yes" : "NOT taken");
		}

		using SetUpFn = void (*)(RE::SWFToCodeFunctionHandler*);
		SetUpFn g_originalSetUp{ nullptr };

		// PipboyMenu's MapCodeObjectFunctions: the game sets up the menu's code object, once per Pip-Boy movie
		void SetUpHook(RE::SWFToCodeFunctionHandler* a_this)
		{
			g_originalSetUp(a_this);
			Listen(static_cast<RE::PipboyMenu*>(a_this));
		}

		void UpdateDataHook(RE::PipboyMapMenu* a_menu)
		{
			g_originalUpdateData(a_menu);
			if (a_menu && a_menu->dataObj) {
				AddBike(*a_menu->dataObj);
			}
		}
	}

	void Install(RE::TESObjectREFR* (*a_bike)())
	{
		g_bike = a_bike;
		REL::Relocation<std::uintptr_t> vtbl{ RE::VTABLE::PipboyMapMenu[0] };
		g_originalUpdateData = reinterpret_cast<UpdateDataFn>(vtbl.write_vfunc(2, reinterpret_cast<std::uintptr_t>(&UpdateDataHook)));
		const bool asKnown = reinterpret_cast<std::uintptr_t>(g_originalUpdateData) == REL::Relocation<std::uintptr_t>{ REL::ID(2224074) }.address();
		REX::INFO("hooked PipboyMapMenu vfunc 2 (UpdateData): the bike's marker on the Pip-Boy map (build 110); it was {}",
			asKnown ? "the game's own (ID 2224074)" : "NOT the game's own: another mod's hook, called on from ours");

		// build 113: where the plugin starts listening for the two moments the map's icons are made (build 111: ProcessEvent and Call)
		REL::Relocation<std::uintptr_t> menuVtbl{ RE::VTABLE::PipboyMenu[0] };
		g_originalSetUp = reinterpret_cast<SetUpFn>(menuVtbl.write_vfunc(2, reinterpret_cast<std::uintptr_t>(&SetUpHook)));
		const bool setUpAsKnown = reinterpret_cast<std::uintptr_t>(g_originalSetUp) == REL::Relocation<std::uintptr_t>{ REL::ID(2224185) }.address();
		REX::INFO("hooked PipboyMenu vfunc 2 (MapCodeObjectFunctions): the bike's icon given Arli's picture, listening on each Pip-Boy "
				  "movie's stage (build 113); it was {}",
			setUpAsKnown ? "the game's own (ID 2224185)" : "NOT the game's own (another mod's hook, called on from ours)");
	}

	void Ready()
	{
		if (g_pictureMounted) {
			return;
		}
		if (!std::filesystem::exists(std::filesystem::path("Data") / kPictureFile)) {
			REX::WARN("map marker: Data\\{} not found: the bike's icon keeps the power armor's drawing", kPictureFile);
			return;
		}
		RE::NiPointer<RE::NiTexture> texture;
		using load_t = void (*)(const char*, bool, RE::NiPointer<RE::NiTexture>*, bool, bool, bool);  // its flags are read as bytes
		static REL::Relocation<load_t> load{ REL::ID(2316549) };  // LoadTextureByPath, as PipboyMapMenu loads the world map (ADA300)
		load(kPictureFile, true, &texture, false, false, false);
		if (!texture) {
			REX::WARN("map marker: {} didn't load: the bike's icon keeps the power armor's drawing", kPictureFile);
			return;
		}
		texture->name = kPictureName;
		// the game's own holder of a picture for a menu; kept for the whole session (never freed, so nothing is let go as the game exits)
		static auto* picture = new RE::BSScaleformExternalTexture{};
		using set_t = bool (*)(RE::BSScaleformExternalTexture*, RE::NiTexture*);  // returns MountImage's answer
		static REL::Relocation<set_t> set{ REL::ID(2287494) };  // BSScaleformExternalTexture::SetTexture: mounts it in the image loader
		g_pictureMounted = set(picture, texture.get());
		if (g_pictureMounted) {
			g_listener = new Listener();  // its first reference is ours, never let go
			g_newData = new NewDataListener();  // as g_listener
			REX::INFO("map marker: Arli's picture ({}) handed to the game's image loader as {}", kPictureFile, kPictureUrl);
		} else {
			REX::WARN("map marker: the game's image loader didn't take {}: the bike's icon keeps the power armor's drawing", kPictureFile);
		}
	}
}
