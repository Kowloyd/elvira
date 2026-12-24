#pragma once
#include <juce_data_structures/juce_data_structures.h>
#include "FactoryPresets.h"

class QexProcessor;

// Factory presets and the user's own, which are files:
// Documents/Queen Elmyra Expanded/Presets/<bank>/<name>.qexpatch
// All functions belong to the message thread. Those that return a String return an error text, or empty.
class PresetManager
{
public:
    struct Entry
    {
        int factory = -1; juce::File file;                    // one of the two
        juce::String name, category, tags, notes, bank;
        bool favourite = false, needsPlay = false;
        bool isFactory() const { return factory >= 0; }
        juce::String key() const { return isFactory() ? "factory/" + name : "user/" + bank + "/" + name; }
        bool hasTag (const juce::String& t) const { return juce::StringArray::fromTokens (tags, ",", "").contains (t); }
    };
    struct Filter { enum Source { All, Factory, Favourites, User, Bank }; Source source = All; juce::String bank, category, tag, search; };
    struct Info { juce::String name, bank, category, tags, notes; };

    explicit PresetManager (QexProcessor& p) : proc (p) {}

    static constexpr const char* extension = ".qexpatch";
    static constexpr const char* bankExtension = ".qexbank";
    juce::File folder() const;
    void setFolder (const juce::File& f) { ownFolder = f; scanned = false; }   // for tests

    const std::vector<Entry>& all();                          // reads the folder when needed
    void rescan() { scanned = false; }
    std::vector<Entry> find (const Filter&);                  // factory order, then user presets by name
    juce::StringArray banks();
    juce::StringArray categories();                           // the ten factory ones, then the user's
    juce::StringArray tags();                                 // most used first
    const Entry* get (const juce::String& key);

    juce::String load (const Entry&);
    juce::String save (const Info&, bool overwrite);          // the present sound
    juce::String change (const Entry&, const Info&);          // name, bank, category, tags, notes
    juce::String duplicate (const Entry&, juce::String* newKey = nullptr);   // a factory preset becomes a user preset
    juce::String remove (const Entry&);                       // to the system's trash
    juce::String createBank (const juce::String&);
    juce::String importFiles (const juce::Array<juce::File>&, const juce::String& bank, int& count);
    juce::String exportPreset (const Entry&, const juce::File&);
    juce::String exportBank (const juce::String& bank, const juce::File&);
    void setFavourite (const Entry&, bool);

private:
    juce::File fileFor (const juce::String& bank, const juce::String& name) const;
    juce::ValueTree stateOf (const Entry&) const;
    static bool write (juce::ValueTree, const juce::File&);
    static juce::String clean (const juce::String&);
    static juce::String cleanTags (const juce::String&);
    void readFavourites(); void writeFavourites();
    juce::String freeName (const juce::String& bank, const juce::String& name) const;

    QexProcessor& proc; juce::File ownFolder; bool scanned = false;
    std::vector<Entry> list; juce::StringArray favourites;
    struct Cached { juce::int64 time = 0, size = 0; Entry entry; }; std::map<juce::String, Cached> cache;
};
