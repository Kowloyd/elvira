#include "PresetManager.h"
#include "../Plugin/PluginProcessor.h"

static const char* const kDefaultBank = "My presets";
static bool isPreset (const juce::XmlElement* x) { return x != nullptr && x->hasTagName ("QEX") && x->getChildByName ("PARAM") != nullptr; }

juce::File PresetManager::folder() const { return ownFolder != juce::File() ? ownFolder : juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Queen Elmyra Expanded").getChildFile ("Presets"); }
juce::String PresetManager::clean (const juce::String& s) { auto t = juce::File::createLegalFileName (s.trim()).trim().substring (0, 80); while (t.startsWithChar ('.') || t.endsWithChar ('.')) t = t.trimCharactersAtStart (".").trimCharactersAtEnd (".").trim(); return t; }
juce::String PresetManager::cleanTags (const juce::String& s) { auto a = juce::StringArray::fromTokens (s.toLowerCase(), ",;", ""); a.trim(); a.removeEmptyStrings(); a.removeDuplicates (true); return a.joinIntoString (","); }
juce::File PresetManager::fileFor (const juce::String& bank, const juce::String& name) const { return folder().getChildFile (clean (bank).isEmpty() ? juce::String (kDefaultBank) : clean (bank)).getChildFile (clean (name) + extension); }
juce::String PresetManager::freeName (const juce::String& bank, const juce::String& name) const { auto n = name; for (int i = 2; fileFor (bank, n).exists(); ++i) n = name + " " + juce::String (i); return n; }

bool PresetManager::write (juce::ValueTree t, const juce::File& f)
{
    if (! t.isValid() || ! f.getParentDirectory().createDirectory()) return false;
    const auto xml = t.createXml(); return xml != nullptr && xml->writeTo (f);   // writes to a temporary file first
}

void PresetManager::readFavourites() { favourites.clear(); const auto f = folder().getChildFile ("Favourites.txt"); if (f.existsAsFile()) favourites.addLines (f.loadFileAsString()); favourites.trim(); favourites.removeEmptyStrings(); }
void PresetManager::writeFavourites() { folder().createDirectory(); folder().getChildFile ("Favourites.txt").replaceWithText (favourites.joinIntoString ("\n")); }

const std::vector<PresetManager::Entry>& PresetManager::all()
{
    if (scanned) return list;
    scanned = true; list.clear(); readFavourites();
    const auto& bank = qe::factoryPresets();
    static const std::vector<bool> plays = [&bank] { std::vector<bool> v; for (auto& p : bank) { qe::FactorySound s; qe::buildPreset (p.recipe, s); v.push_back (s.needsPlay); } return v; }();
    for (size_t i = 0; i < bank.size(); ++i) { Entry e; e.factory = (int) i; e.name = bank[i].name; e.category = qe::presetCategories[bank[i].category].name; e.tags = bank[i].tags; e.bank = "Factory"; e.needsPlay = plays[i]; e.favourite = favourites.contains (e.key()); list.push_back (e); }

    auto files = folder().findChildFiles (juce::File::findFiles, true, juce::String ("*") + extension); files.sort();
    std::map<juce::String, Cached> next;
    for (auto& f : files)
    {
        const auto parent = f.getParentDirectory(); if (parent != folder() && parent.getParentDirectory() != folder()) continue;   // one level of banks
        const auto path = f.getFullPathName(); Cached c; const auto old = cache.find (path);
        if (old != cache.end() && old->second.time == f.getLastModificationTime().toMilliseconds() && old->second.size == f.getSize()) c = old->second;
        else
        {
            const auto xml = juce::XmlDocument::parse (f); if (! isPreset (xml.get())) continue;
            c.time = f.getLastModificationTime().toMilliseconds(); c.size = f.getSize(); c.entry.category = xml->getStringAttribute ("presetCategory"); c.entry.tags = cleanTags (xml->getStringAttribute ("presetTags")); c.entry.notes = xml->getStringAttribute ("presetNotes");
        }
        c.entry.file = f; c.entry.name = f.getFileNameWithoutExtension(); c.entry.bank = parent == folder() ? juce::String() : parent.getFileName(); c.entry.favourite = favourites.contains (c.entry.key());
        next[path] = c; list.push_back (c.entry);
    }
    cache = std::move (next); return list;
}

std::vector<PresetManager::Entry> PresetManager::find (const Filter& f)
{
    std::vector<Entry> r; const auto words = juce::StringArray::fromTokens (f.search.toLowerCase(), " ", "\"");
    for (auto& e : all())
    {
        if ((f.source == Filter::Factory && ! e.isFactory()) || (f.source == Filter::Favourites && ! e.favourite) || (f.source == Filter::User && e.isFactory()) || (f.source == Filter::Bank && (e.isFactory() || e.bank != f.bank))) continue;
        if ((f.category.isNotEmpty() && e.category != f.category) || (f.tag.isNotEmpty() && ! e.hasTag (f.tag))) continue;
        const auto text = (e.name + " " + e.category + " " + e.tags + " " + e.bank + " " + e.notes).toLowerCase(); bool match = true; for (auto& w : words) match = match && text.contains (w.unquoted());
        if (match) r.push_back (e);
    }
    std::stable_sort (r.begin(), r.end(), [] (const Entry& a, const Entry& b) { return a.isFactory() != b.isFactory() ? a.isFactory() : ! a.isFactory() && a.name.compareNatural (b.name) < 0; });
    return r;
}

juce::StringArray PresetManager::banks()
{
    juce::StringArray b; for (auto& d : folder().findChildFiles (juce::File::findDirectories, false)) if (! d.isHidden()) b.add (d.getFileName());
    b.sortNatural(); return b;
}
juce::StringArray PresetManager::categories() { juce::StringArray c, own; for (auto& p : qe::presetCategories) c.add (p.name); for (auto& e : all()) if (e.category.isNotEmpty() && ! c.contains (e.category)) own.addIfNotAlreadyThere (e.category); own.sortNatural(); c.addArray (own); return c; }
juce::StringArray PresetManager::tags()
{
    std::map<juce::String, int> n; for (auto& e : all()) for (auto& t : juce::StringArray::fromTokens (e.tags, ",", "")) if (t.isNotEmpty()) ++n[t];
    std::vector<std::pair<juce::String, int>> v (n.begin(), n.end()); std::stable_sort (v.begin(), v.end(), [] (auto& a, auto& b) { return a.second > b.second; }); juce::StringArray r; for (auto& t : v) r.add (t.first); return r;
}
const PresetManager::Entry* PresetManager::get (const juce::String& key) { for (auto& e : all()) if (e.key() == key) return &e; return nullptr; }

juce::ValueTree PresetManager::stateOf (const Entry& e) const
{
    juce::ValueTree t; if (e.isFactory()) t = proc.factoryState (e.factory); else if (const auto xml = juce::XmlDocument::parse (e.file)) t = juce::ValueTree::fromXml (*xml);
    if (t.isValid()) { t.setProperty ("patchName", e.name, nullptr); t.setProperty ("presetCategory", e.category, nullptr); t.setProperty ("presetTags", e.tags, nullptr); t.setProperty ("presetNotes", e.notes, nullptr); }
    return t;
}

juce::String PresetManager::load (const Entry& e)
{
    if (! e.isFactory() && ! e.file.existsAsFile()) { rescan(); return "This preset is no longer there."; }
    proc.rememberSound();
    if (e.isFactory()) proc.loadFactoryPreset (e.factory); else if (! proc.loadPatchFile (e.file)) return "This preset is damaged and was not loaded.";
    proc.patchName = e.name; proc.presetKey = e.key(); return {};
}

juce::String PresetManager::save (const Info& i, bool overwrite)
{
    const auto name = clean (i.name); if (name.isEmpty()) return "Give the preset a name.";
    const auto bank = clean (i.bank).isEmpty() ? juce::String (kDefaultBank) : clean (i.bank); const auto f = fileFor (bank, name);
    if (f.exists() && ! overwrite) return "This bank already has a preset with that name.";
    const auto before = proc.patchName; proc.patchName = name; auto t = proc.presetState(); proc.patchName = before;
    t.setProperty ("presetCategory", i.category.trim(), nullptr); t.setProperty ("presetTags", cleanTags (i.tags), nullptr); t.setProperty ("presetNotes", i.notes, nullptr);
    if (! write (t, f)) return "The preset could not be written to " + f.getParentDirectory().getFullPathName();
    proc.patchName = name; proc.presetKey = "user/" + bank + "/" + name; rescan(); return {};
}

juce::String PresetManager::change (const Entry& e, const Info& i)
{
    if (e.isFactory()) return "Factory presets cannot be changed. Duplicate it first.";
    const auto name = clean (i.name); if (name.isEmpty()) return "Give the preset a name.";
    const auto bank = clean (i.bank).isEmpty() ? juce::String (kDefaultBank) : clean (i.bank); const auto to = fileFor (bank, name); const bool moves = to != e.file, onlyCase = moves && to.getFullPathName().equalsIgnoreCase (e.file.getFullPathName());
    if (moves && ! onlyCase && to.exists()) return "This bank already has a preset with that name.";
    auto t = stateOf (e); if (! t.isValid()) return "This preset is damaged.";
    t.setProperty ("patchName", name, nullptr); t.setProperty ("presetCategory", i.category.trim(), nullptr); t.setProperty ("presetTags", cleanTags (i.tags), nullptr); t.setProperty ("presetNotes", i.notes, nullptr);
    if (onlyCase && ! e.file.moveFileTo (to)) return "The preset could not be renamed.";
    if (! write (t, to)) return "The preset could not be written.";
    if (moves && ! onlyCase && ! e.file.deleteFile()) { to.deleteFile(); return "The old file could not be removed, so nothing was changed."; }
    Entry now = e; now.name = name; now.bank = bank; now.file = to;
    if (const int k = favourites.indexOf (e.key()); k >= 0) { favourites.set (k, now.key()); writeFavourites(); }
    if (proc.presetKey == e.key()) { proc.presetKey = now.key(); proc.patchName = name; }
    rescan(); return {};
}

juce::String PresetManager::duplicate (const Entry& e, juce::String* newKey)
{
    const auto bank = e.isFactory() || e.bank.isEmpty() ? juce::String (kDefaultBank) : e.bank; const auto name = freeName (bank, e.isFactory() ? e.name : e.name + " copy"); auto t = stateOf (e); if (t.isValid()) t.setProperty ("patchName", name, nullptr);
    if (! write (t, fileFor (bank, name))) return "The copy could not be written.";
    if (newKey) *newKey = "user/" + bank + "/" + name;
    rescan(); return {};
}

juce::String PresetManager::remove (const Entry& e)
{
    if (e.isFactory()) return "Factory presets cannot be deleted.";
    if (! e.file.moveToTrash()) return "The preset could not be moved to the trash.";
    favourites.removeString (e.key()); writeFavourites(); rescan(); return {};
}

juce::String PresetManager::createBank (const juce::String& name) { const auto n = clean (name); if (n.isEmpty()) return "Give the bank a name."; const auto d = folder().getChildFile (n); if (d.exists()) return "This bank exists already."; return d.createDirectory() ? juce::String() : juce::String ("The bank could not be created."); }

juce::String PresetManager::importFiles (const juce::Array<juce::File>& files, const juce::String& bank, int& count)
{
    count = 0; juce::String problem; constexpr juce::int64 most = 16 * 1024 * 1024;
    auto take = [&] (const juce::String& text, const juce::String& name, const juce::String& into)
    {
        const auto xml = juce::XmlDocument::parse (text); if (! isPreset (xml.get()) || clean (name).isEmpty()) { problem = "Not a preset: " + name; return; }
        auto t = juce::ValueTree::fromXml (*xml); const auto n = freeName (into, clean (name)); t.setProperty ("patchName", n, nullptr); if (write (t, fileFor (into, n))) ++count; else problem = "Could not write " + n;
    };
    for (auto& f : files)
    {
        if (f.hasFileExtension (bankExtension))
        {
            juce::ZipFile zip (f); if (zip.getNumEntries() == 0) { problem = "Not a bank: " + f.getFileName(); continue; }
            auto into = clean (f.getFileNameWithoutExtension()); if (into.isEmpty()) into = kDefaultBank; const auto base = into; for (int i = 2; folder().getChildFile (into).exists(); ++i) into = base + " " + juce::String (i);
            for (int i = 0; i < juce::jmin (5000, zip.getNumEntries()); ++i)
            {
                const auto* z = zip.getEntry (i); if (! z->filename.endsWithIgnoreCase (extension) || z->uncompressedSize > most) continue;   // only the last part of the stored path is used
                const std::unique_ptr<juce::InputStream> in (zip.createStreamForEntry (i)); if (in == nullptr) continue;
                juce::MemoryBlock data; in->readIntoMemoryBlock (data, (juce::pointer_sized_int) most); take (data.toString(), z->filename.replaceCharacter ('\\', '/').fromLastOccurrenceOf ("/", false, false).dropLastCharacters (9), into);
            }
        }
        else if (f.getSize() <= most) take (f.loadFileAsString(), f.getFileNameWithoutExtension(), bank.isEmpty() ? juce::String (kDefaultBank) : bank);
        else problem = "Too large: " + f.getFileName();
    }
    rescan(); return problem;
}

juce::String PresetManager::exportPreset (const Entry& e, const juce::File& f) { return write (stateOf (e), f.withFileExtension (extension)) ? juce::String() : juce::String ("The preset could not be written there."); }

juce::String PresetManager::exportBank (const juce::String& bank, const juce::File& f)
{
    juce::ZipFile::Builder zip; int n = 0; for (auto& e : all()) if (! e.isFactory() && e.bank == bank) { zip.addFile (e.file, 6, e.file.getFileName()); ++n; }
    if (n == 0) return "This bank is empty.";
    juce::TemporaryFile temp (f.withFileExtension (bankExtension)); { juce::FileOutputStream out (temp.getFile()); if (! out.openedOk() || ! zip.writeToStream (out, nullptr)) return "The bank could not be written there."; }
    return temp.overwriteTargetFileWithTemporary() ? juce::String() : juce::String ("The bank could not be written there.");
}

void PresetManager::setFavourite (const Entry& e, bool on) { all(); if (on) favourites.addIfNotAlreadyThere (e.key()); else favourites.removeString (e.key()); writeFavourites(); for (auto& x : list) if (x.key() == e.key()) x.favourite = on; }
