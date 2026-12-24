#pragma once
#include "Controls.h"

// Preset browser: filters on the left, the list, and the selected preset with everything one can do to it.
class PresetPage final : public PageBase
{
public:
    explicit PresetPage (QexProcessor&);
    ~PresetPage() override;
    void refresh();
    void paint (juce::Graphics&) override;

    void step (int direction);                    // next or previous preset of the present list
    void beginSave();                             // cursor in the name field, ready to save
    // Also used by the checks
    void setFilter (const PresetManager::Filter&);
    void select (const juce::String& key, bool load);
    int numShown() const { return (int) shown.size(); }
    juce::String selectedKey() const { return selected; }

private:
    class Rows; class Side; class Categories;
    void rebuild();                               // the list, after a filter or the files changed
    void showDetails();
    void report (const juce::String& error, const juce::String& done = {});
    PresetManager::Info info() const;
    const PresetManager::Entry* entry() { return proc.presets.get (selected); }

    PresetManager::Filter filter; std::vector<PresetManager::Entry> shown; juce::String selected, message, seenKey; bool failed = false; int askDelete = 0;
    std::vector<std::pair<juce::String, PresetManager::Filter>> sources; juce::StringArray categories; std::vector<int> categoryCount;
    std::unique_ptr<Rows> rowModel; std::unique_ptr<Side> sideModel; std::unique_ptr<Categories> categoryModel;
    juce::ListBox rows, side, categoryList;
    juce::TextEditor search, name, tags, notes; juce::ComboBox tag, bank, category;
    juce::OwnedArray<juce::TextButton> buttons; juce::TextButton *deleteButton = nullptr, *changeButton = nullptr, *overButton = nullptr, *backButton = nullptr, *copyButton = nullptr, *exportButton = nullptr, *exportBankButton = nullptr, *star = nullptr;
    std::unique_ptr<juce::FileChooser> chooser;
};
