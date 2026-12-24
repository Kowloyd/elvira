#include "PresetPage.h"

using Filter = PresetManager::Filter;

static void drawStar (juce::Graphics& g, juce::Point<float> c, float r, bool on) { juce::Path p; p.addStar (c, 5, r * 0.45f, r); g.setColour (on ? look::amber : look::faded.withAlpha (0.45f)); if (on) g.fillPath (p); else g.strokePath (p, juce::PathStrokeType (1)); }

class PresetPage::Rows final : public juce::ListBoxModel
{
public:
    explicit Rows (PresetPage& p) : page (p) {}
    int getNumRows() override { return (int) page.shown.size(); }
    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool sel) override
    {
        if (row >= getNumRows()) return;
        const auto& e = page.shown[(size_t) row]; const bool playing = e.key() == page.proc.presetKey;
        if (sel) { g.setColour (look::groove); g.fillAll(); } else if (row % 2) { g.setColour (look::steel.withAlpha (0.35f)); g.fillAll(); }
        drawStar (g, { 14, (float) h * 0.5f }, 7, e.favourite);
        g.setFont (look::print (13.5f, playing)); g.setColour (playing ? look::amber : look::bone); g.drawText (e.name, 30, 0, 212, h, juce::Justification::centredLeft, true);
        g.setFont (look::print (12.5f)); g.setColour (look::faded); g.drawText (e.isFactory() ? e.category : e.bank + (e.category.isEmpty() ? juce::String() : " / " + e.category), 246, 0, 156, h, juce::Justification::centredLeft, true);
        g.drawText (e.tags.replace (",", ", "), 408, 0, w - 412 - 44, h, juce::Justification::centredLeft, true);
        if (e.needsPlay) { g.setColour (look::verdigris); g.drawText ("Play", w - 42, 0, 34, h, juce::Justification::centredRight); }
    }
    void listBoxItemClicked (int row, const juce::MouseEvent& e) override { if (row < getNumRows() && e.x < 28) { const auto x = page.shown[(size_t) row]; page.proc.presets.setFavourite (x, ! x.favourite); page.rebuild(); } else pick (row); }
    void selectedRowsChanged (int row) override { if (! quiet) pick (row); }
    juce::String getTooltipForRow (int row) override { return row < getNumRows() && page.shown[(size_t) row].needsPlay ? "Switch Play on, or start the host" : juce::String(); }
    bool quiet = false;
private:
    void pick (int row) { if (row >= 0 && row < getNumRows()) { const auto k = page.shown[(size_t) row].key(); if (k != page.selected || k != page.proc.presetKey) page.select (k, true); } }
    PresetPage& page;
};

class PresetPage::Side final : public juce::ListBoxModel
{
public:
    explicit Side (PresetPage& p) : page (p) {}
    int getNumRows() override { return (int) page.sources.size(); }
    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool sel) override { if (row >= getNumRows()) return; if (sel) { g.setColour (look::groove); g.fillAll(); } g.setColour (sel ? look::bone : look::faded.brighter (0.2f)); g.setFont (look::print (13)); const bool own = page.sources[(size_t) row].second.source == Filter::Bank; g.drawText (page.sources[(size_t) row].first, own ? 22 : 8, 0, w - 24, h, juce::Justification::centredLeft, true); }
    void selectedRowsChanged (int row) override { if (quiet || row < 0 || row >= getNumRows()) return; const auto f = page.sources[(size_t) row].second; page.filter.source = f.source; page.filter.bank = f.bank; page.rebuild(); }
    bool quiet = false;
private:
    PresetPage& page;
};

class PresetPage::Categories final : public juce::ListBoxModel
{
public:
    explicit Categories (PresetPage& p) : page (p) {}
    int getNumRows() override { return page.categories.size() + 1; }
    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool sel) override
    {
        if (row >= getNumRows()) return; if (sel) { g.setColour (look::groove); g.fillAll(); } const int n = page.categoryCount[(size_t) row];
        g.setColour (n == 0 ? look::faded.withAlpha (0.5f) : sel ? look::bone : look::faded.brighter (0.2f)); g.setFont (look::print (13)); g.drawText (row == 0 ? juce::String ("All categories") : page.categories[row - 1], 8, 0, w - 44, h, juce::Justification::centredLeft, true); g.drawText (juce::String (n), w - 40, 0, 32, h, juce::Justification::centredRight);
    }
    void selectedRowsChanged (int row) override { if (quiet || row < 0) return; page.filter.category = row == 0 ? juce::String() : page.categories[row - 1]; page.rebuild(); }
    bool quiet = false;
private:
    PresetPage& page;
};

PresetPage::PresetPage (QexProcessor& p) : PageBase (p)
{
    rowModel = std::make_unique<Rows> (*this); sideModel = std::make_unique<Side> (*this); categoryModel = std::make_unique<Categories> (*this);
    for (auto [l, m, r, h, t] : { std::tuple { &side, (juce::ListBoxModel*) sideModel.get(), juce::Rectangle<int> { 22, 38, 214, 190 }, 21, "Where to look" }, { &categoryList, categoryModel.get(), juce::Rectangle<int> { 22, 264, 214, 352 }, 22, "Categories" }, { &rows, rowModel.get(), juce::Rectangle<int> { 250, 38, 640, 578 }, 24, "Presets" } })
    { l->setModel (m); l->setRowHeight (h); l->setBounds (r); l->setTitle (t); l->setOutlineThickness (1); addAndMakeVisible (l); }
    auto field = [this] (juce::TextEditor& t, juce::Rectangle<int> r, const char* title, const char* empty) { t.setBounds (r); t.setTitle (title); t.setTextToShowWhenEmpty (empty, look::faded.withAlpha (0.7f)); t.setFont (look::print (13.5f)); t.setIndents (6, 4); t.setSelectAllWhenFocused (true); addAndMakeVisible (t); };
    field (search, { 334, 7, 250, 24 }, "Search", "Search name, tag or category"); search.onTextChange = [this] { filter.search = search.getText(); rebuild(); }; search.onEscapeKey = [this] { search.clear(); filter.search = {}; rebuild(); }; search.onReturnKey = [this] { if (! shown.empty()) { rows.grabKeyboardFocus(); select (shown[0].key(), true); } };
    tag.setBounds (594, 7, 150, 24); tag.setTitle ("Tag"); tag.onChange = [this] { filter.tag = tag.getSelectedId() <= 1 ? juce::String() : tag.getText(); rebuild(); }; addAndMakeVisible (tag);

    const int x = 906, w = 272; field (name, { x, 58, w - 50, 26 }, "Name", "Name"); field (tags, { x, 202, w, 26 }, "Tags", "dark, bass, slow"); field (notes, { x, 252, w, 84 }, "Notes", ""); notes.setMultiLine (true); notes.setReturnKeyStartsNewLine (true); notes.setSelectAllWhenFocused (false);
    for (auto [c, y, t] : { std::tuple { &bank, 106, "Bank" }, { &category, 154, "Category" } }) { c->setBounds (x, y, w, 26); c->setEditableText (true); c->setTitle (t); addAndMakeVisible (c); } bank.setTooltip ("Choose one of your banks, or type a new name");
    auto button = [this] (const char* n, int bx, int by, int bw, std::function<void()> f, const char* tip = "") { auto* b = buttons.add (new juce::TextButton (n)); b->setBounds (bx, by, bw, 26); b->onClick = std::move (f); b->setTooltip (tip); addAndMakeVisible (b); return b; };
    star = button ("Fav", x + w - 44, 58, 44, [this] { if (const auto* e = entry()) { const auto c = *e; proc.presets.setFavourite (c, ! c.favourite); rebuild(); } }, "Favourite");
    const int half = (w - 6) / 2, r = x + half + 6;
    button ("Save as new", x, 366, half, [this] { report (proc.presets.save (info(), false), "Saved."); selected = proc.presetKey; rebuild(); }, "Saves the sound you hear now under this name");
    overButton = button ("Save over", r, 366, half, [this] { if (const auto* e = entry(); e != nullptr && ! e->isFactory()) { auto i = info(); i.name = e->name; i.bank = e->bank; report (proc.presets.save (i, true), "Saved."); rebuild(); } }, "Replaces the selected preset with the sound you hear now");
    changeButton = button ("Apply name and tags", x, 396, w, [this] { if (const auto* e = entry()) { const auto c = *e; const auto i = info(); const auto err = proc.presets.change (c, i); report (err, "Changed."); if (err.isEmpty()) { for (auto& n : proc.presets.all()) if (! n.isFactory() && n.name.equalsIgnoreCase (juce::File::createLegalFileName (i.name.trim())) && (n.bank == i.bank.trim() || i.bank.trim().isEmpty())) selected = n.key(); } rebuild(); } }, "Renames or moves the selected preset. Its sound stays as it was saved.");
    copyButton = button ("Duplicate", x, 426, half, [this] { if (const auto* e = entry()) { const auto c = *e; juce::String k; report (proc.presets.duplicate (c, &k), "Copied to your presets."); if (k.isNotEmpty()) { filter = {}; search.setText ({}, false); selected = k; } rebuild(); } }, "A factory preset becomes one of yours");
    deleteButton = button ("Delete", r, 426, half, [this]
    {
        const auto* e = entry(); if (e == nullptr) return; if (askDelete == 0) { askDelete = 120; deleteButton->setButtonText ("Really delete?"); return; }
        askDelete = 0; const auto c = *e; report (proc.presets.remove (c), "Moved to the trash."); selected = {}; rebuild();
    }, "Moves the file to the trash");
    button ("Import", x, 472, half, [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Import presets or banks", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory), "*.qexpatch;*.qexbank");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems, [this] (const juce::FileChooser& f) { if (f.getResults().isEmpty()) return; int n = 0; const auto err = proc.presets.importFiles (f.getResults(), bank.getText() == "Factory" ? juce::String() : bank.getText(), n); report (n == 0 ? err : juce::String(), juce::String (n) + (n == 1 ? " preset imported." : " presets imported.") + (err.isEmpty() ? juce::String() : " " + err)); rebuild(); });
    }, "Preset files or whole banks");
    exportButton = button ("Export", r, 472, half, [this]
    {
        if (const auto* e = entry()) { const auto c = *e; chooser = std::make_unique<juce::FileChooser> ("Export preset", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile (juce::File::createLegalFileName (c.name) + PresetManager::extension), "*.qexpatch");
            chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting, [this, c] (const juce::FileChooser& f) { if (f.getResult() != juce::File()) report (proc.presets.exportPreset (c, f.getResult()), "Exported."); }); }
    });
    exportBankButton = button ("Export bank", x, 502, half, [this]
    {
        const auto* e = entry(); if (e == nullptr || e->isFactory()) return; const auto b = e->bank; chooser = std::make_unique<juce::FileChooser> ("Export bank", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile (b + PresetManager::bankExtension), "*.qexbank");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting, [this, b] (const juce::FileChooser& f) { if (f.getResult() != juce::File()) report (proc.presets.exportBank (b, f.getResult()), "Bank exported."); });
    }, "All presets of this bank in one file");
    button ("Show folder", r, 502, half, [this] { proc.presets.folder().createDirectory(); proc.presets.folder().revealToUser(); proc.presets.rescan(); });
    button ("Init sound", x, 548, half, [this] { proc.rememberSound(); proc.loadStarterPatch (0); proc.presetKey = {}; selected = {}; rebuild(); }, "An empty starting point"); backButton = button ("Previous sound", r, 548, half, [this] { proc.undoRandomize(); proc.presetKey = {}; rows.repaint(); }, "Back to the sound before the last load, and forward again");
    selected = proc.presetKey; rebuild();
}
PresetPage::~PresetPage() { rows.setModel (nullptr); side.setModel (nullptr); categoryList.setModel (nullptr); }

PresetManager::Info PresetPage::info() const { return { name.getText(), bank.getText() == "Factory" ? juce::String() : bank.getText(), category.getText(), tags.getText(), notes.getText() }; }
void PresetPage::report (const juce::String& e, const juce::String& done) { failed = e.isNotEmpty(); message = failed ? e : done; repaint(); }
void PresetPage::setFilter (const Filter& f) { filter = f; search.setText (f.search, false); rebuild(); }

void PresetPage::rebuild()
{
    auto& m = proc.presets; shown = m.find (filter);
    sources = { { "All presets", {} }, { "Factory", { Filter::Factory, {}, {}, {}, {} } }, { "Favourites", { Filter::Favourites, {}, {}, {}, {} } }, { "My presets, all banks", { Filter::User, {}, {}, {}, {} } } };
    const auto banks = m.banks(); for (auto& b : banks) sources.push_back ({ b, { Filter::Bank, b, {}, {}, {} } });
    int row = 0; for (size_t i = 0; i < sources.size(); ++i) if (sources[i].second.source == filter.source && sources[i].second.bank == filter.bank) row = (int) i;
    sideModel->quiet = true; side.updateContent(); side.selectRow (row, true); sideModel->quiet = false; side.repaint();
    categories = m.categories(); auto any = filter; any.category = {}; const auto base = m.find (any); categoryCount.assign ((size_t) categories.size() + 1, 0); categoryCount[0] = (int) base.size(); for (auto& e : base) if (const int i = categories.indexOf (e.category); i >= 0) ++categoryCount[(size_t) i + 1];
    categoryModel->quiet = true; categoryList.updateContent(); categoryList.selectRow (filter.category.isEmpty() ? 0 : categories.indexOf (filter.category) + 1, true); categoryModel->quiet = false; categoryList.repaint();
    tag.clear (juce::dontSendNotification); tag.addItem ("Any tag", 1); int id = 2, chosen = 1; for (auto& t : m.tags()) { if (t == filter.tag) chosen = id; tag.addItem (t, id++); } tag.setSelectedId (chosen, juce::dontSendNotification);
    int at = -1; for (size_t i = 0; i < shown.size(); ++i) if (shown[i].key() == selected) at = (int) i;
    rowModel->quiet = true; rows.updateContent(); if (at >= 0) rows.selectRow (at); else rows.deselectAllRows(); rowModel->quiet = false; rows.repaint();
    showDetails(); repaint();
}

void PresetPage::showDetails()
{
    const auto* e = entry(); auto& m = proc.presets;
    bank.clear (juce::dontSendNotification); bank.addItemList (m.banks(), 1); if (bank.getNumItems() == 0) bank.addItem ("My presets", 1); category.clear (juce::dontSendNotification); category.addItemList (m.categories(), 1);
    name.setText (e ? e->name : proc.patchName, false); bank.setText (e && e->isFactory() ? juce::String ("Factory") : e ? e->bank : juce::String ("My presets"), juce::dontSendNotification); category.setText (e ? e->category : juce::String(), juce::dontSendNotification); tags.setText (e ? e->tags.replace (",", ", ") : juce::String(), false); notes.setText (e ? e->notes : juce::String(), false);
    const bool own = e != nullptr && ! e->isFactory(); changeButton->setEnabled (own); overButton->setEnabled (own); deleteButton->setEnabled (own); exportBankButton->setEnabled (own); copyButton->setEnabled (e != nullptr); exportButton->setEnabled (e != nullptr); star->setEnabled (e != nullptr);
    star->setColour (juce::TextButton::textColourOffId, e && e->favourite ? look::amber : look::faded); askDelete = 0; deleteButton->setButtonText ("Delete");
}

void PresetPage::select (const juce::String& key, bool load)
{
    selected = key; const auto* e = entry(); if (e == nullptr) return;
    if (load) { const auto c = *e; report (proc.presets.load (c), {}); seenKey = proc.presetKey; }
    int at = -1; for (size_t i = 0; i < shown.size(); ++i) if (shown[i].key() == key) at = (int) i; rowModel->quiet = true; if (at >= 0) rows.selectRow (at); rowModel->quiet = false;
    showDetails(); rows.repaint();
}

void PresetPage::step (int d)
{
    if (shown.empty()) setFilter ({}); if (shown.empty()) return;
    int at = d > 0 ? -1 : (int) shown.size(); for (size_t i = 0; i < shown.size(); ++i) if (shown[i].key() == proc.presetKey) at = (int) i;
    const int n = (int) shown.size(); select (shown[(size_t) ((at + d + n) % n)].key(), true);
}

void PresetPage::beginSave()
{
    if (const auto* e = entry(); e == nullptr || e->isFactory()) { bank.setText ("My presets", juce::dontSendNotification); name.setText (proc.patchName, false); }
    report ({}, "Name it, then choose Save as new."); name.grabKeyboardFocus();
}

void PresetPage::refresh()
{
    if (askDelete > 0 && --askDelete == 0) deleteButton->setButtonText ("Delete");
    backButton->setEnabled (proc.canUndoRandomize());
    if (seenKey != proc.presetKey) { seenKey = proc.presetKey; if (proc.presetKey.isNotEmpty()) { selected = proc.presetKey; rebuild(); } else rows.repaint(); }
}

void PresetPage::paint (juce::Graphics& g)
{
    paintPanel (g); const int x = 906; title (g, "Browse", 22, 6, look::zinc); title (g, "Categories", 22, 234, look::zinc); title (g, "Presets", 250, 6, look::amber, 80); title (g, "Selected", x, 6, look::verdigris, 100);
    g.setFont (look::print (12.5f)); g.setColour (look::faded); g.drawText (juce::String (shown.size()) + (shown.size() == 1 ? " preset" : " presets"), 750, 9, 140, 20, juce::Justification::centredRight);
    for (auto [t, y] : { std::pair { "Name", 42 }, { "Bank", 90 }, { "Category", 138 }, { "Tags", 186 }, { "Notes", 236 } }) label (g, t, x, y);
    g.setColour (look::groove); for (int y : { 460, 536 }) g.drawHorizontalLine (y, (float) x, 1178); g.setColour (failed ? look::rust : look::amber); g.setFont (look::print (12.5f)); g.drawFittedText (message, x, 578, 272, 38, juce::Justification::topLeft, 2, 0.85f);
    if (shown.empty()) { g.setColour (look::faded); g.setFont (look::print (14)); }
}
