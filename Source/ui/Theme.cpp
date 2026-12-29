#include "Skin.h"
#include "BinaryData.h"
#include "Light.h"

namespace ht::theme
{
namespace
{
    juce::Image halve (const juce::Image& src)
    {
        juce::Image out (juce::Image::ARGB, juce::jmax (1, src.getWidth() / 2), juce::jmax (1, src.getHeight() / 2), true);
        const juce::Image::BitmapData in (src, juce::Image::BitmapData::readOnly);
        juce::Image::BitmapData to (out, juce::Image::BitmapData::writeOnly);
        for (int y = 0; y < out.getHeight(); ++y)
            for (int x = 0; x < out.getWidth(); ++x)
            {
                const auto* a = in.getPixelPointer (x * 2, y * 2);
                const auto* b = in.getPixelPointer (x * 2, juce::jmin (in.height - 1, y * 2 + 1));
                auto* d = to.getPixelPointer (x, y);
                const int step = in.width > x * 2 + 1 ? 4 : 0;
                for (int c = 0; c < 4; ++c) d[c] = (juce::uint8) ((a[c] + a[c + step] + b[c] + b[c + step] + 2) >> 2);     // premultiplied, so a plain mean is right
            }
        return out;
    }

    // Brushed grain: long horizontal streaks, fine noise and a few scratches, stored as black or white with alpha.
    juce::Image makeGrain()
    {
        constexpr int w = 1024, h = 256;
        juce::Image img (juce::Image::ARGB, w, h, true);
        juce::Image::BitmapData d (img, juce::Image::BitmapData::writeOnly);
        juce::Random r (2001);
        for (int y = 0; y < h; ++y)
        {
            const float row = (r.nextFloat() - 0.5f) * 0.10f;
            float slow = 0, fast = 0;
            for (int x = -200; x < w; ++x)
            {
                slow += (r.nextFloat() - 0.5f) * 0.05f - slow * 0.015f;
                fast += ((r.nextFloat() - 0.5f) * 0.55f - fast) * 0.25f;
                if (x < 0) continue;
                const float v = juce::jlimit (-0.5f, 0.5f, row + slow * 0.55f + fast * 0.55f + (r.nextFloat() - 0.5f) * 0.05f);
                d.setPixelColour (x, y, (v > 0 ? juce::Colours::white : juce::Colours::black).withAlpha (std::abs (v) * (v > 0 ? 0.6f : 1.0f)));
            }
        }
        juce::Graphics g (img);
        for (int i = 0; i < 26; ++i)
        {
            const float x = r.nextFloat() * w, y = r.nextFloat() * h, len = 20 + r.nextFloat() * 130, a = (r.nextFloat() - 0.5f) * 0.9f;
            g.setColour (juce::Colours::white.withAlpha (0.05f + r.nextFloat() * 0.10f));
            g.drawLine (x, y, x + len * std::cos (a), y + len * std::sin (a), 0.7f);
        }
        return img;
    }

    struct Assets
    {
        static juce::Image load (const juce::String& resource)
        {
            int n = 0;
            const auto* d = BinaryData::getNamedResource (resource.toRawUTF8(), n);
            jassert (d != nullptr);                              // listed in CMakeLists.txt and the .jucer file?
            return d == nullptr ? juce::Image (juce::Image::ARGB, 8, 8, true) : juce::ImageFileFormat::loadFrom (d, (size_t) n).convertedToFormat (juce::Image::ARGB);
        }
        Typefaces type;
        juce::Image images[(int) Art::count];
        juce::Image grain = makeGrain();
        std::map<std::tuple<int, int, int>, juce::Image> scaled;
        std::map<juce::String, juce::Image> textures;

        Assets()
        {
            type = skin().typefaces();
            for (int i = 0; i < (int) Art::count; ++i) images[i] = load (skin().artName ((Art) i));
        }

        const juce::Image& at (Art a, int w, int h)
        {
            if (scaled.size() > 80) scaled.clear();              // dragging the window through many sizes
            auto& slot = scaled[{ (int) a, w, h }];
            if (slot.isNull())
            {
                slot = images[(int) a];
                while (slot.getWidth() >= w * 2 && slot.getHeight() >= h * 2) slot = halve (slot);
                slot = slot.rescaled (w, h, juce::Graphics::highResamplingQuality);
            }
            return slot;
        }
    };
    Assets& assets() { juce::SharedResourcePointer<Assets> a; return *a; }    // kept alive by Look

    bool skinIsPixel() { return assets().type.pixel; }
    int unitFor (float h) { return h < 17 ? 1 : h < 27 ? 2 : juce::roundToInt (h / 10.0f); }
}

// ------------------------------------------------------------------- Type
juce::Font text (float h, bool bold)
{
    const auto& t = assets().type; const int unit = unitFor (h);
    const auto o = juce::FontOptions (bold ? t.bold : t.regular);
    return juce::Font (t.pixel ? o.withHeight (10.0f * (float) unit) : o.withPointHeight (unit == 1 ? t.size : t.large * 0.5f * (float) unit));
}
juce::Font display (float h) { return juce::Font (juce::FontOptions (assets().type.display).withHeight (h)); }

float textWidth (const juce::String& s, float h, bool bold) { return juce::GlyphArrangement::getStringWidth (text (h, bold), assets().type.capitals ? s.toUpperCase() : s); }

// Places text on whole pixels, so the bitmap face stays sharp whatever the justification.
void drawText (juce::Graphics& g, const juce::String& str, juce::Rectangle<float> r, float h, juce::Colour c, juce::Justification j, bool bold)
{
    const auto& type = assets().type;
    const float unit = type.pixel ? (float) unitFor (h) : 0.0f, cap = type.pixel ? 7.0f * unit : type.cap * (unitFor (h) == 1 ? type.size : type.large * 0.5f * (float) unitFor (h));
    auto font = text (h, bold);
    juce::String s (type.capitals ? str.toUpperCase() : str);
    float w = juce::GlyphArrangement::getStringWidth (font, s) - unit;
    if (! type.pixel && w > r.getWidth() && w * 0.86f <= r.getWidth())       // outline fonts can narrow a little instead of being cut short
    {
        font.setHorizontalScale (r.getWidth() / w); w = r.getWidth();
    }
    else if (w > r.getWidth() + 1)
    {
        while (s.length() > 1 && w > r.getWidth()) { s = s.dropLastCharacters (1); w = juce::GlyphArrangement::getStringWidth (font, s.trimEnd() + ".") - unit; }
        s = s.trimEnd() + ".";
    }
    const float x = j.testFlags (juce::Justification::right) ? r.getRight() - w : j.testFlags (juce::Justification::left) ? r.getX() : r.getCentreX() - w * 0.5f;
    const float y = j.testFlags (juce::Justification::top) ? r.getY() + cap : j.testFlags (juce::Justification::bottom) ? r.getBottom() - 2 * juce::jmax (1.0f, unit) : r.getCentreY() + 0.5f * cap;
    g.setFont (font);
    g.setColour (c);
    g.drawSingleLineText (s, juce::roundToInt (x), juce::roundToInt (y));
}

// ------------------------------------------------- Drawn by the active skin
void chromeText (juce::Graphics& g, const juce::String& s, juce::Rectangle<float> r, float h, juce::Justification j) { skin().chromeText (g, s, r, h, j); }
void bevel (juce::Graphics& g, juce::Rectangle<float> r, bool raised, int depth) { skin().bevel (g, r, raised, depth); }
void metal (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour a, juce::Colour b, float grain) { skin().metal (g, r, a, b, grain); }
void plate (juce::Graphics& g, juce::Rectangle<float> r)     { skin().plate (g, r); }
void well (juce::Graphics& g, juce::Rectangle<float> r)      { skin().well (g, r); }
void window (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& title, float height, float inset) { skin().window (g, r, title, height, inset); }
void titleSlot (juce::Graphics& g, juce::Rectangle<float> r) { skin().titleSlot (g, r); }
void page (juce::Graphics& g, juce::Rectangle<float> r)      { skin().page (g, r); }
void lcd (juce::Graphics& g, juce::Rectangle<float> r)       { skin().lcd (g, r); }
void glass (juce::Graphics& g, juce::Rectangle<float> r)     { skin().glass (g, r); }
void trace (juce::Graphics& g, const juce::Path& p, juce::Colour c, float w) { skin().trace (g, p, c, w); }
void area (juce::Graphics& g, const juce::Path& p, juce::Rectangle<float> r, float pitch, float alpha) { skin().area (g, p, r, pitch, alpha); }
// Changes of state are cross-fades between the finished drawings, so that everything arrives exactly at the look it has at rest.
template <typename Draw>
static void blend (juce::Graphics& g, juce::Rectangle<float> r, float amount, Draw&& draw)
{
    if (amount <= 0) return;
    if (amount >= 1) { draw(); return; }
    const juce::Graphics::ScopedSaveState state (g);
    g.reduceClipRegion (r.expanded (5).getSmallestIntegerContainer());
    g.beginTransparencyLayer (amount); draw(); g.endTransparencyLayer();
}
void led (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c, float on)
{
    if (on < 1) skin().led (g, r, c, false);
    blend (g, r, on, [&] { skin().led (g, r, c, true); });
}
void face (juce::Graphics& g, juce::Rectangle<float> r, float on, float over, float down, float flash)
{
    const auto& s = skin(); const bool lit = on > 0.5f;
    if (down < 1)
    {
        if (over < 1)
        {
            if (on < 1) s.face (g, r, false, false, false);
            blend (g, r, on, [&] { s.face (g, r, true, false, false); });
        }
        blend (g, r, over, [&] { s.face (g, r, lit, true, false); });
    }
    blend (g, r, down, [&] { s.face (g, r, lit, over > 0.5f, true); });
    if (down > 0) s.press (g, s.keyShape (r), down);
    if (flash > 0) s.flash (g, s.keyShape (r), flash);
}
void field (juce::Graphics& g, juce::Rectangle<float> r, float lit)
{
    if (lit < 1) skin().field (g, r, false);
    blend (g, r, lit, [&] { skin().field (g, r, true); });
}
void ladder (juce::Graphics& g, juce::Rectangle<float> r, float level, bool vertical) { skin().ladder (g, r, level, vertical); }
void drawPane (juce::Graphics& g, Pane p, juce::Rectangle<float> r, int i) { skin().pane (g, p, r, i); }

void arrow (juce::Graphics& g, juce::Point<float> c, int dir, juce::Colour col)
{
    g.setColour (col);
    const float x = std::floor (c.x), y = std::floor (c.y);
    for (int i = 0; i < 4; ++i)
    {
        const auto k = (float) i, len = 1 + 2 * k;
        if (dir == 0)      g.fillRect (x - k, y - 2 + k, len, 1.0f);
        else if (dir == 2) g.fillRect (x - k, y + 1 - k, len, 1.0f);
        else if (dir == 1) g.fillRect (x + 2 - k, y - k, 1.0f, len);
        else               g.fillRect (x - 2 + k, y - k, 1.0f, len);
    }
}

// ----------------------------------------------------------------- Artwork
juce::Image art (Art a) { return assets().images[(int) a]; }
const juce::Image& grainTile() { return assets().grain; }
juce::Image texture (const void* key, int w, int h, const std::function<void (juce::Image&)>& paint)
{
    auto& i = assets().textures["texture" + juce::String::toHexString ((juce::pointer_sized_int) key)];
    if (i.isNull()) { i = juce::Image (juce::Image::ARGB, w, h, true); paint (i); }
    return i;
}

void drawArt (juce::Graphics& g, Art a, juce::Rectangle<float> dest)
{
    const float s = juce::jlimit (0.25f, 4.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    const int w = juce::jmax (1, juce::roundToInt (dest.getWidth() * s)), h = juce::jmax (1, juce::roundToInt (dest.getHeight() * s));
    g.setOpacity (1);
    g.drawImageTransformed (assets().at (a, w, h), juce::AffineTransform::scale (dest.getWidth() / (float) w, dest.getHeight() / (float) h).translated (dest.getX(), dest.getY()));
}

void drawArtCrop (juce::Graphics& g, Art a, juce::Rectangle<float> dest, juce::Point<float> centre, float zoom, float darken)
{
    const auto img = art (a);
    const juce::Graphics::ScopedSaveState state (g);
    g.reduceClipRegion (dest.toNearestInt());
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    g.setOpacity (1);
    g.drawImageTransformed (img, juce::AffineTransform::translation (-centre.x * (float) img.getWidth(), -centre.y * (float) img.getHeight())
                                     .scaled (zoom * dest.getWidth() / (float) img.getWidth()).translated (dest.getCentreX(), dest.getCentreY()));
    if (darken > 0) { g.setColour (ground.withAlpha (darken)); g.fillRect (dest); }
}

void drawBlades (juce::Graphics& g, juce::Rectangle<float> d, bool flipX, bool flipY)
{
    const juce::Graphics::ScopedSaveState state (g);
    g.addTransform (juce::AffineTransform::scale (flipX ? -1.0f : 1.0f, flipY ? -1.0f : 1.0f, d.getCentreX(), d.getCentreY()));
    drawArt (g, Art::blades, d);
}

void Backdrop::draw (juce::Graphics& g, juce::Component& c, const std::function<void (juce::Graphics&)>& paint)
{
    const float s = juce::jlimit (1.0f, 3.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    const int w = juce::roundToInt ((float) c.getWidth() * s), h = juce::roundToInt ((float) c.getHeight() * s);
    if (w <= 0 || h <= 0) return;
    if (image.isNull() || image.getWidth() != w || image.getHeight() != h)
    {
        image = juce::Image (juce::Image::ARGB, w, h, true);
        juce::Graphics ig (image);
        ig.addTransform (juce::AffineTransform::scale (s));
        paint (ig);
        scale = s;
    }
    g.setOpacity (1);
    g.drawImageTransformed (image, juce::AffineTransform::scale (1.0f / scale));
}

// ------------------------------------------------------------ LookAndFeel
Look::Look() : keepAssets (std::make_shared<juce::SharedResourcePointer<Assets>>()) { refresh(); }

void Look::refresh()
{
    skin();                                                       // sets the colours the first time
    using namespace juce;
    setColour (PopupMenu::backgroundColourId, gun);
    setColour (PopupMenu::textColourId, label);
    setColour (ComboBox::textColourId, ice);
    setColour (TextButton::textColourOffId, buttonInk);
    setColour (TextButton::textColourOnId, onAccent);
    setColour (TextEditor::backgroundColourId, screen);
    setColour (TextEditor::textColourId, ice);
    setColour (TextEditor::highlightColourId, cobalt);
    setColour (TextEditor::highlightedTextColourId, onAccent);
    setColour (CaretComponent::caretColourId, hot);
    setColour (Label::textColourId, label);
    setColour (ListBox::backgroundColourId, Colours::transparentBlack);
    setColour (AlertWindow::textColourId, label);
    setColour (AlertWindow::backgroundColourId, gun);
}

juce::Typeface::Ptr Look::getTypefaceForFont (const juce::Font& f)
{
    if (f.getTypefaceName() == juce::Font::getDefaultSansSerifFontName()) return assets().type.bold;
    return LookAndFeel_V4::getTypefaceForFont (f);
}

void Look::drawComboBox (juce::Graphics& g, int w, int h, bool down, int, int, int, int, juce::ComboBox& box)
{
    const juce::Rectangle<float> r (0, 0, (float) w, (float) h);
    if (box.getProperties()["quiet"] && ! box.isMouseOver (true) && ! box.isPopupActive())                       // waiting in the background: only its place is marked
    {
        g.setColour (steel.withAlpha (0.35f)); g.drawRect (r, 1.0f); arrow (g, { r.getRight() - 7, r.getCentreY() }, 2, steel); return;
    }
    auto& feel = motion::feel (box); const bool open = box.isPopupActive();
    const float over = feel.over (box.isMouseOver (true) || box.hasKeyboardFocus (true) || open), pressed = feel.down (down || open);      // stays pressed while its menu is open
    field (g, r, over);
    const auto b = r.withLeft (r.getRight() - 14).reduced (1);
    face (g, b, 0, over, pressed, feel.flash());
    arrow (g, b.getCentre().translated (0, std::round (pressed)), 2, arrowInk);
}
void Look::positionComboBoxText (juce::ComboBox& b, juce::Label& l)
{
    l.setBounds (2, (b.getHeight() - 12) / 2, b.getWidth() - 16, 12);
    l.setBorderSize ({ 1, 3, 1, 0 });
    l.setMinimumHorizontalScale (1.0f);
    l.setFont (text (10, true));
}

// The switch of a sound source: a power symbol that is lit or dark, and the name beside it the same.
void Look::drawPower (juce::Graphics& g, juce::ToggleButton& b, bool over, bool down)
{
    const Halo::Scope beyond (b);
    const float h = (float) b.getHeight(); auto& feel = motion::feel (b); const float on = feel.on (b.getToggleState()), hover = feel.over (over), pressed = feel.down (down);
    const juce::Rectangle<float> key (1, 1 + std::round (pressed), 20, h - 2); const auto c = key.getCentre();
    g.setColour (juce::Colours::black); g.fillRect (key); bevel (g, key, false, 1);
    g.setGradientFill ({ unlit.interpolatedWith (volt, on), 0, key.getY(), juce::Colour (0xff060a18).interpolatedWith (cobalt, on), 0, key.getBottom(), false }); g.fillRect (key.reduced (1));
    light::bloom (g, c, 13, ice, 0.55f * on + 0.20f * hover);
    const auto ink_ = juce::Colour (0xff4a5a80).interpolatedWith (juce::Colours::white, juce::jmax (on, 0.5f * hover)); juce::Path ring; ring.addCentredArc (c.x, c.y + 0.5f, 3.6f, 3.6f, 0, 0.75f, juce::MathConstants<float>::twoPi - 0.75f, true);
    g.setColour (ink_); g.strokePath (ring, juce::PathStrokeType (1.4f)); g.fillRect (std::round (c.x) - 0.7f, c.y - 4.2f, 1.4f, 4.6f);
    drawText (g, b.getButtonText(), { 26, 0, (float) b.getWidth() - 26, h }, 10, titleOff.interpolatedWith (titleInk, juce::jmax (on, hover * 0.6f)), juce::Justification::centredLeft, true);
}

void Look::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool down)
{
    if (b.getProperties()["power"]) { drawPower (g, b, over, down); return; }
    const Halo::Scope beyond (b);
    const float h = (float) b.getHeight();
    auto& feel = motion::feel (b); const float on = feel.on (b.getToggleState()), hover = feel.over (over), pressed = feel.down (down), flash = feel.flash();
    const juce::Rectangle<float> lamp (3, std::floor ((h - 9) * 0.5f) + std::round (pressed), 9, 9);            // the lamp is the button: it goes down a little
    const auto colour = h < 17 ? ice : volt;                                                                    // brighter in title bars
    led (g, lamp, colour, on);
    light::bloom (g, lamp.getCentre(), 10, colour, 0.75f * flash * flash + 0.22f * hover);
    drawText (g, b.getButtonText(), { 17, 0, (float) b.getWidth() - 17, h }, 10, (h < 17 ? titleDim : b.getProperties()["inWell"] ? faint : dim).interpolatedWith (h < 17 ? titleInk : b.getProperties()["inWell"] ? wellInk : ink, juce::jmax (on, hover)), juce::Justification::centredLeft, true);
}

void Look::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    if (b.getProperties()["bare"]) return;                                                            // text on a display
    auto& feel = motion::feel (b);
    const float on = feel.on (b.getToggleState()), hover = feel.over (over && b.isEnabled()), pressed = feel.down (down);
    face (g, b.getLocalBounds().toFloat(), on, hover, pressed, feel.flash());
    if (b.hasKeyboardFocus (false)) { g.setColour (ice); g.drawRect (b.getLocalBounds().reduced (2)); }
}
void Look::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat();
    auto& feel = motion::feel (b); const float hover = feel.over (over), pressed = std::round (feel.down (down));
    if (b.getProperties()["bare"]) { drawText (g, b.getButtonText(), r, 20, ice.interpolatedWith (hot, hover), juce::Justification::centredLeft, true); return; }
    r.translate (pressed, pressed);
    const auto t = b.getButtonText();
    const auto c = b.isEnabled() ? b.findColour (juce::TextButton::textColourOffId).interpolatedWith (b.findColour (juce::TextButton::textColourOnId), feel.on (b.getToggleState())) : steel;
    if (t == "<" || t == ">") { arrow (g, r.getCentre(), t == "<" ? 3 : 1, c); return; }
    if (b.isEnabled() && c.getPerceivedBrightness() > 0.5f) drawText (g, t, r.translated (1, 1), 10, juce::Colours::black.withAlpha (skinIsPixel() ? 0.8f : 0.35f), juce::Justification::centred, true);
    drawText (g, t, r, 10, c, juce::Justification::centred, true);
    if (const auto* lamp = b.getProperties().getVarPointer ("lamp"))                                            // 0 off, 1 on, 2 working
    {
        const Halo::Scope beyond (b); const juce::Rectangle<float> at ((float) b.getWidth() - 9, 3, 5, 5); const int s = *lamp; g.setColour (juce::Colours::black); g.fillRect (at.expanded (1));
        g.setColour (s == 0 ? unlit : s == 1 ? ice : juce::Colours::white); g.fillRect (at); if (s > 0) light::bloom (g, at.getCentre(), s == 1 ? 6.0f : 9.0f, ice, s == 1 ? 0.5f : 0.9f);
    }
}

void Look::drawPopupMenuBackgroundWithOptions (juce::Graphics& g, int w, int h, const juce::PopupMenu::Options&)
{
    const juce::Rectangle<float> r (0, 0, (float) w, (float) h);
    skin().menu (g, r);
}
juce::Component* Look::getParentComponentForMenuOptions (const juce::PopupMenu::Options& o)
{
    if (auto* p = o.getParentComponent()) return p;                                                              // a menu that belongs to another menu
    for (auto* c = o.getTargetComponent(); c != nullptr; c = c->getParentComponent()) if (c->getProperties()["menuStage"]) return c;
    return nullptr;
}
// A list opens with its present choice over the box, if all of the list has room that way. If not, it opens whole above or
// below, wherever it fits, rather than being cut short at the edge of the window and having to be scrolled.
juce::PopupMenu::Options Look::getOptionsForComboBoxPopupMenu (juce::ComboBox& box, juce::Label& label)
{
    auto o = LookAndFeel_V4::getOptionsForComboBoxPopupMenu (box, label);
    const auto* stage = getParentComponentForMenuOptions (o); if (stage == nullptr) return o;
    int y = getPopupMenuBorderSize(), tallest = 0, chosen = -1;
    for (juce::PopupMenu::MenuItemIterator i (*box.getRootMenu()); i.next();)
    {
        auto& item = i.getItem(); int w = 0, h = 0;
        if (item.isSectionHeader) getIdealPopupMenuSectionHeaderSizeWithOptions (item.text, -1, w, h, o); else getIdealPopupMenuItemSizeWithOptions (item.text, item.isSeparator, -1, w, h, o);
        if (item.itemID != 0 && item.itemID == box.getSelectedId()) chosen = y;
        y += h; tallest = juce::jmax (tallest, y); if (item.shouldBreakAfter) y = getPopupMenuBorderSize();
    }
    const int room = stage->getHeight() - 30, top = stage->getLocalPoint (&box, juce::Point<int>()).y - chosen; tallest += getPopupMenuBorderSize();
    return tallest > room || (chosen >= 0 && top >= 4 && top + tallest <= stage->getHeight() - 8) ? o : o.withItemThatMustBeVisible (0);
}
void Look::getIdealPopupMenuItemSize (const juce::String& s, bool separator, int, int& w, int& h)
{
    w = separator ? 50 : (int) textWidth (s, 10, true) + 46;
    h = separator ? kMenuRow / 2 : kMenuRow;
}
void Look::getIdealPopupMenuSectionHeaderSizeWithOptions (const juce::String& s, int, int& w, int& h, const juce::PopupMenu::Options&) { w = (int) textWidth (s, 10, true) + 30; h = kMenuRow; }
void Look::drawPopupMenuColumnSeparatorWithOptions (juce::Graphics& g, const juce::Rectangle<int>& area, const juce::PopupMenu::Options&)
{
    const auto r = area.toFloat().withSizeKeepingCentre (2, (float) area.getHeight() - 2 * kMenuInset);
    g.setColour (shade); g.fillRect (r.withWidth (1)); g.setColour (steel.withAlpha (0.6f)); g.fillRect (r.withTrimmedLeft (1));
}
void Look::drawPopupMenuUpDownArrow (juce::Graphics& g, int w, int h, bool up)
{
    g.setColour (gun); g.fillRect (2, 0, w - 4, h); arrow (g, { (float) (w / 2), (float) (h / 2) }, up ? 0 : 2, ice);
}
void Look::drawPopupMenuItemWithOptions (juce::Graphics& g, const juce::Rectangle<int>& area, bool highlighted, const juce::PopupMenu::Item& item, const juce::PopupMenu::Options&)
{
    const auto r = area.reduced (kMenuInset, 0).toFloat();
    if (item.isSeparator)
    {
        const float y = std::floor (r.getCentreY()); g.setColour (shade); g.fillRect (r.getX(), y - 1, r.getWidth(), 1.0f);
        g.setColour (steel.withAlpha (0.6f)); g.fillRect (r.getX(), y, r.getWidth(), 1.0f); return;
    }
    const float lit = menus.lit (&item, highlighted && item.isEnabled);
    if (lit > 0)
    {
        g.setColour (cobalt.withMultipliedAlpha (lit)); g.fillRect (r);
        if (lit < 1) light::glint (g, light::box (r), lit, 60, onAccent, 0.30f * (1 - lit));                   // the light slides in with the bar
    }
    if (item.isTicked)                                                                                          // the current choice glows for a moment as the menu opens
    {
        const juce::Rectangle<float> lamp (r.getX() + 5, r.getCentreY() - 4, 8, 8);
        led (g, lamp, volt, 1); light::bloom (g, lamp.getCentre(), 15, volt, 0.9f * menus.fresh (&item));
    }
    const auto c = ! item.isEnabled ? steel : label.interpolatedWith (onAccent, lit);
    if (item.text.length() > 3 && item.text.substring (1, 3) == "  ")                                          // "I  Delay": the letters are not equally wide, the names line up all the same
    {
        drawText (g, item.text.substring (0, 1), r.withTrimmedLeft (17).withWidth (10), 10, item.isEnabled ? ice.interpolatedWith (onAccent, lit) : c, juce::Justification::centred, true);
        drawText (g, item.text.substring (3), r.withTrimmedLeft (32), 10, c, juce::Justification::centredLeft, true);
    }
    else drawText (g, item.text, r.withTrimmedLeft (17), 10, c, juce::Justification::centredLeft, true);
    if (item.subMenu != nullptr && (item.itemID == 0 || item.subMenu->getNumItems() > 0)) arrow (g, { r.getRight() - 9 + std::round (lit), r.getCentreY() }, 1, c);
}
void Look::drawPopupMenuSectionHeader (juce::Graphics& g, const juce::Rectangle<int>& area, const juce::String& s)
{
    // The band sits inside its row with a pixel to spare above and below, and carries the same light mark as the title of a window
    const auto r = area.toFloat().reduced (0, 1);
    g.setGradientFill ({ cobaltLo.brighter (0.2f), r.getX(), 0, ground, r.getRight(), 0, false }); g.fillRect (r);
    g.setColour (ice); g.fillRect (r.withWidth (2));
    drawText (g, s, r.withTrimmedLeft (8), 10, titleInk, juce::Justification::centredLeft, true);
}

void Look::drawScrollbar (juce::Graphics& g, juce::ScrollBar& bar, int x, int y, int w, int h, bool vertical, int start, int size, bool over, bool down)
{
    g.setColour (gutter); g.fillRect (x, y, w, h);
    g.setColour (gunHi);
    for (int k = 0; skinIsPixel() && k < (vertical ? h : w); k += 2) if (vertical) g.fillRect (x + (k / 2 % 2), y + k, w, 1); else g.fillRect (x + k, y, 1, h);
    const auto r = (vertical ? juce::Rectangle<int> (x, start, w, size) : juce::Rectangle<int> (start, y, size, h)).toFloat();
    auto& feel = motion::feel (bar);
    face (g, r, feel.on (down), feel.over (over || down), 0);
    g.setColour (skinIsPixel() ? juce::Colours::black.withAlpha (0.6f) : buttonInk.withAlpha (0.6f));
    for (int k = -2; k <= 2; ++k) if (vertical) g.fillRect (r.getX() + 3, std::floor (r.getCentreY()) + (float) k * 3, r.getWidth() - 6, 1.0f);
}

static juce::TextLayout tooltipLayout (const juce::String& tip)
{
    juce::AttributedString s; s.append (tip, text (10, true), read); s.setLineSpacing (3);
    juce::TextLayout l; l.createLayout (s, 280.0f); return l;
}
juce::Rectangle<int> Look::getTooltipBounds (const juce::String& tip, juce::Point<int> pos, juce::Rectangle<int> area)
{
    const auto l = tooltipLayout (tip);
    const int w = (int) std::ceil (l.getWidth()) + 16, h = (int) std::ceil (l.getHeight()) + 13;
    return juce::Rectangle<int> (pos.x > area.getCentreX() ? pos.x - (w + 12) : pos.x + 20, pos.y > area.getCentreY() ? pos.y - (h + 6) : pos.y + 14, w, h).constrainedWithin (area);
}
void Look::drawTooltip (juce::Graphics& g, const juce::String& tip, int w, int h)
{
    const juce::Rectangle<float> r (0, 0, (float) w, (float) h);
    g.setColour (screen); g.fillRect (r);
    g.setColour (volt); g.drawRect (r, 1.0f);
    g.fillRect (1.0f, 1.0f, 3.0f, (float) h - 2);
    tooltipLayout (tip).draw (g, { 10, 6, (float) w - 14, (float) h - 10 });
}

void Look::fillTextEditorBackground (juce::Graphics& g, int w, int h, juce::TextEditor& e)
{
    if (skinIsPixel()) { g.setColour (screen); g.fillRect (0, 0, w, h); }
    else field (g, { 0, 0, (float) w, (float) h }, motion::feel (e).over (e.hasKeyboardFocus (true)));
}
void Look::drawLabel (juce::Graphics& g, juce::Label& l)
{
    if (auto* box = dynamic_cast<juce::ComboBox*> (l.getParentComponent()); box != nullptr && box->getSelectedItemIndex() == 0 && box->getProperties().contains ("prompt"))
    {
        drawText (g, box->getProperties()["prompt"].toString(), l.getLocalBounds().toFloat().withTrimmedLeft (3), 10, box->getProperties()["quiet"] ? mute : read, juce::Justification::centredLeft); return;      // an empty row asks for something
    }
    // List boxes show their choice in a label
    if (! assets().type.capitals || l.isBeingEdited() || dynamic_cast<juce::ComboBox*> (l.getParentComponent()) == nullptr) { LookAndFeel_V4::drawLabel (g, l); return; }
    drawText (g, l.getText(), l.getLocalBounds().toFloat().withTrimmedLeft (3), 10, l.findColour (juce::Label::textColourId), juce::Justification::centredLeft, true);
}
void Look::drawTextEditorOutline (juce::Graphics& g, int w, int h, juce::TextEditor& e)
{
    if (! skinIsPixel()) return;                              // the field already has its edge
    bevel (g, { 0, 0, (float) w, (float) h }, false, 2);
    if (const float lit = motion::feel (e).over (e.hasKeyboardFocus (true)); lit > 0) { g.setColour (volt.withMultipliedAlpha (lit)); g.drawRect (0, 0, w, h); }
}
void Look::drawCornerResizer (juce::Graphics& g, int w, int h, bool over, bool)
{
    for (int i = 0; i < 3; ++i)
    {
        const float o = 3.0f + (float) i * 4;
        g.setColour (shade); g.drawLine ((float) w - o + 1, (float) h, (float) w, (float) h - o + 1, 1.5f);
        g.setColour (over ? ice : silver);  g.drawLine ((float) w - o, (float) h, (float) w, (float) h - o, 1.0f);
    }
}
void Look::drawAlertBox (juce::Graphics& g, juce::AlertWindow& a, const juce::Rectangle<int>& textArea, juce::TextLayout& layout)
{
    window (g, a.getLocalBounds().toFloat().reduced (1), a.getComponentID().isEmpty() ? juce::String ("Message") : a.getComponentID());
    layout.draw (g, textArea.toFloat());
}
} // namespace ht::theme
