#pragma once

// Drawing into the game's menus (Flash, through Scaleform): plain shapes and lines of text in the game's font. Up to build 184 these were ModifyMenu.cpp's
// own; since build 185 the saddlebags' weight on the transfer screen is drawn with them too.
namespace Drawing
{
	using Scaleform::GFx::Movie;
	using Scaleform::GFx::Value;

	inline constexpr std::uint32_t kWhite = 0xFFFFFF, kBlack = 0x000000;  // the game turns white into the HUD's colour
	inline constexpr double        kAscent = 0.95, kCapHeight = 0.711, kGutter = 2.0;  // of the game's font, and Flash's text margin
	inline constexpr auto          kBold = "$MAIN_Font_Bold";

	inline bool Add(Value& a_parent, const Value& a_child)
	{
		const std::array<Value, 1> child{ a_child };
		return a_parent.Invoke("addChild", child);
	}

	inline bool Child(Value& a_parent, const char* a_name, Value& a_out)
	{
		const std::array<Value, 1> name{ Value(a_name) };
		return a_parent.Invoke("getChildByName", &a_out, name) && a_out.IsObject();
	}

	inline double Number(const Value& a_of, const char* a_name)
	{
		Value v;
		if (!a_of.GetMember(a_name, &v)) {
			return 0.0;
		}
		return v.IsNumber() ? v.GetNumber() : v.IsInt() ? v.GetInt() : v.IsUInt() ? v.GetUInt() : 0.0;
	}

	// Draws a shape anew from closed outlines. They must not overlap: Flash leaves out what two outlines of one fill both cover.
	// (Build 47 made its corners from crossing rectangles, so the little square where they crossed was missing.)
	using Point = std::array<double, 2>;
	using Outline = std::vector<Point>;

	inline bool Fill(Value& a_shape, std::uint32_t a_colour, const std::vector<Outline>& a_outlines)
	{
		Value graphics;
		if (!a_shape.IsObject() || !a_shape.GetMember("graphics", &graphics) || !graphics.IsObject()) {
			return false;
		}
		graphics.Invoke("clear");
		const std::array<Value, 2> fill{ Value(a_colour), Value(1.0) };
		bool                       ok = graphics.Invoke("beginFill", fill);
		for (const auto& o : a_outlines) {
			for (std::size_t i = 0; i <= o.size(); ++i) {
				const auto&                at = o[i % o.size()];
				const std::array<Value, 2> to{ Value(at[0]), Value(at[1]) };
				ok = graphics.Invoke(i == 0 ? "moveTo" : "lineTo", to) && ok;
			}
		}
		graphics.Invoke("endFill");
		return ok;
	}

	inline bool AddShape(Movie& a_movie, Value& a_parent, Value& a_shape, std::uint32_t a_colour, const std::vector<Outline>& a_outlines)
	{
		a_movie.CreateObject(&a_shape, "flash.display.Shape");
		return Fill(a_shape, a_colour, a_outlines) && Add(a_parent, a_shape);
	}

	inline Outline Box(double a_x, double a_y, double a_width, double a_height)
	{
		return { { a_x, a_y }, { a_x + a_width, a_y }, { a_x + a_width, a_y + a_height }, { a_x, a_y + a_height } };
	}

	enum class Align { kLeft, kCenter, kRight };

	// one line of text at a_x (its left end, middle or right end), its letters standing on a_base
	inline bool AddText(Movie& a_movie, Value& a_parent, Value& a_text, const char* a_font, double a_size, double a_x, double a_base, double a_width, const char* a_string, Align a_align = Align::kLeft)
	{
		Value format;
		a_movie.CreateObject(&a_text, "flash.text.TextField");
		a_movie.CreateObject(&format, "flash.text.TextFormat");
		if (!a_text.IsObject() || !format.IsObject()) {
			return false;
		}
		format.SetMember("font", Value(a_font));
		format.SetMember("size", Value(a_size));
		format.SetMember("color", Value(kWhite));
		format.SetMember("align", Value(a_align == Align::kLeft ? "left" : a_align == Align::kCenter ? "center" : "right"));
		a_text.SetMember("embedFonts", Value(true));
		a_text.SetMember("selectable", Value(false));
		a_text.SetMember("mouseEnabled", Value(false));
		a_text.SetMember("width", Value(a_width));
		a_text.SetMember("height", Value(a_size * 1.7));
		a_text.SetMember("x", Value(a_align == Align::kLeft ? a_x - kGutter : a_align == Align::kCenter ? a_x - a_width * 0.5 : a_x - a_width + kGutter));
		a_text.SetMember("y", Value(a_base - kGutter - kAscent * a_size));
		a_text.SetMember("defaultTextFormat", format);  // before the text: it decides how the text looks
		a_text.SetMember("text", Value(a_string));
		return Add(a_parent, a_text);
	}

	// where a text's letters stand when they are centred on a_middle
	constexpr double Base(double a_middle, double a_size) { return a_middle + kCapHeight * a_size * 0.5; }
}
