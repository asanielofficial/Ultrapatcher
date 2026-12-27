#include "PluginLibrary.h"

#include "IndexData.h"
#include "Modules.h"
#include "PluginInstall.h"
#include "PluginProcessor.h"
#include "Theme.h"

namespace
{
using namespace library;

bool isArm()
{
   #if JUCE_ARM
    return true;
   #else
    return false;
   #endif
}

juce::String formatBytes (juce::int64 bytes)
{
    if (bytes <= 0)
        return {};

    return bytes > 1024 * 1024 ? juce::String ((double) bytes / (1024.0 * 1024.0), 1) + " MB"
                               : juce::String ((double) bytes / 1024.0, 0) + " KB";
}

juce::String stars (int n) { return juce::String::repeatedString (juce::String::fromUTF8 ("\xe2\x98\x85"), n); }

juce::String extensionFor (const juce::String& format)
{
    if (format == "CLAP") return ".clap";
    if (format == "VST3") return ".vst3";
    if (format == "LV2")  return ".lv2";
    if (format == "AU")   return ".component";
    return {};
}

//==============================================================================
class LibraryComponent final : public juce::Component,
                               private juce::ListBoxModel,
                               private juce::ChangeListener,
                               private juce::Timer
{
public:
    explicit LibraryComponent (UltrapatcherProcessor& p)
        : proc (p),
          catalog (p.getDataFolder().getChildFile ("catalog.json")),
          index (bundledIndexJson(), p.getDataFolder().getChildFile ("index.json")),
          progressBar (progressValue)
    {
        for (auto* b : { &installedTab, &indexTab })
        {
            b->setClickingTogglesState (true);
            b->setRadioGroupId (41);
            addAndMakeVisible (*b);
        }

        installedTab.setToggleState (true, juce::dontSendNotification);
        installedTab.onClick = [this] { setMode (false); };
        indexTab.onClick = [this] { setMode (true); };

        searchBox.setTextToShowWhenEmpty ("Search name, vendor, library, tag, licence...", juce::Colours::grey);
        searchBox.onTextChange = [this] { filterChanged(); };
        addAndMakeVisible (searchBox);

        auto addCombo = [this] (juce::ComboBox& box, juce::Label& label, const juce::String& text)
        {
            label.setText (text, juce::dontSendNotification);
            label.setFont (juce::FontOptions (12.0f));
            addAndMakeVisible (label);
            addAndMakeVisible (box);
            box.onChange = [this] { filterChanged(); };
        };

        addCombo (kindBox, kindLabel, "Kind");
        addCombo (categoryBox, categoryLabel, "Category");
        addCombo (formatBox, formatLabel, "Format");
        addCombo (vendorBox, vendorLabel, "Vendor");
        addCombo (libraryBox, libraryLabel, "Library / collection");
        addCombo (licenceBox, licenceLabel, "Licence");
        addCombo (tagBox, tagLabel, "Tag");
        addCombo (platformBox, platformLabel, "Runs on");
        addCombo (sourceBox, sourceLabel, "Source");
        addCombo (ratingBox, ratingLabel, "Rating");

        favouritesOnly.setButtonText ("Favourites only");
        favouritesOnly.onClick = [this] { filterChanged(); };
        openOnly.setButtonText ("Open-source licences only");
        openOnly.onClick = [this] { filterChanged(); };
        addAndMakeVisible (favouritesOnly);
        addAndMakeVisible (openOnly);

        clearButton.onClick = [this] { clearFilters(); };
        addAndMakeVisible (clearButton);

        listBox.setModel (this);
        listBox.setRowHeight (46);
        addAndMakeVisible (listBox);

        detail.setMultiLine (true);
        detail.setReadOnly (true);
        detail.setScrollbarsShown (true);
        detail.setCaretVisible (false);
        addAndMakeVisible (detail);

        // installed controls
        favouriteToggle.setButtonText ("Favourite");
        favouriteToggle.onClick = [this] { commitMeta(); };
        ratingEdit.addItem ("No rating", 1);
        for (int i = 1; i <= 5; ++i) ratingEdit.addItem (juce::String (i) + (i == 1 ? " star" : " stars"), i + 1);
        ratingEdit.onChange = [this] { commitMeta(); };
        tagsEdit.setTextToShowWhenEmpty ("tags, separated by commas", juce::Colours::grey);
        tagsEdit.onFocusLost = [this] { commitMeta(); };
        tagsEdit.onReturnKey = [this] { commitMeta(); };
        notesEdit.setTextToShowWhenEmpty ("notes", juce::Colours::grey);
        notesEdit.setMultiLine (true);
        notesEdit.setReturnKeyStartsNewLine (true);
        notesEdit.onFocusLost = [this] { commitMeta(); };
        addToPatchButton.onClick = [this] { addSelectedToPatch(); };

        // index controls
        openPageButton.onClick = [this] { if (auto* e = selectedEntry()) if (e->pageUrl().isNotEmpty()) juce::URL (e->pageUrl()).launchInDefaultBrowser(); };
        checkButton.onClick = [this] { checkRelease(); };
        installButton.onClick = [this] { installOrCancel(); };
        discoverButton.onClick = [this] { discoverNew(); };
        assetBox.onChange = [this] { updateButtons(); };

        for (auto* c : std::initializer_list<juce::Component*> { &favouriteToggle, &ratingEdit, &tagsEdit, &notesEdit, &addToPatchButton,
                                                                  &openPageButton, &checkButton, &assetBox, &installButton, &progressBar,
                                                                  &discoverButton, &statusLabel })
            addAndMakeVisible (*c);

        statusLabel.setJustificationType (juce::Justification::centredLeft);
        statusLabel.setFont (juce::FontOptions (12.0f));
        progressBar.setPercentageDisplay (true);

        proc.addChangeListener (this);
        rebuildInstalled();
        setMode (false);
        setSize (1040, 660);
    }

    ~LibraryComponent() override
    {
        proc.removeChangeListener (this);
        *cancelFlag = true;
    }

    //==========================================================================
    void paint (juce::Graphics& g) override
    {
        g.fillAll (theme::pal().face);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (10);

        auto top = r.removeFromTop (30);
        installedTab.setBounds (top.removeFromLeft (110));
        top.removeFromLeft (4);
        indexTab.setBounds (top.removeFromLeft (130));
        top.removeFromLeft (10);
        discoverButton.setBounds (top.removeFromRight (150));
        top.removeFromRight (6);
        searchBox.setBounds (top);

        r.removeFromTop (8);
        statusLabel.setBounds (r.removeFromBottom (22));

        auto filters = r.removeFromLeft (190);
        r.removeFromLeft (8);
        auto details = r.removeFromRight (juce::jmin (330, r.getWidth() / 2));
        r.removeFromRight (8);
        listBox.setBounds (r);

        layoutFilters (filters);
        layoutDetails (details);
    }

    // Test hooks
    void selectRow (int row) { listBox.selectRow (row); }
    int numRows() { return getNumRows(); }
    void showIndex (bool on)
    {
        (on ? indexTab : installedTab).setToggleState (true, juce::dontSendNotification);
        setMode (on);
    }
    void setSearch (const juce::String& s) { searchBox.setText (s, true); }

private:
    //==========================================================================
    struct Row
    {
        juce::PluginDescription desc;
        UserMeta meta;
        juce::String licence;
    };

    bool indexMode = false;
    UltrapatcherProcessor& proc;
    Catalog catalog;
    Index index;
    std::vector<Row> installed;
    std::vector<int> shownInstalled;
    std::vector<juce::String> shownIndex;   // entry ids
    bool updatingUi = false;

    juce::TextButton installedTab { "Installed" }, indexTab { "Browse" };
    juce::TextEditor searchBox;
    juce::Label kindLabel, categoryLabel, formatLabel, vendorLabel, libraryLabel, licenceLabel, tagLabel, platformLabel, sourceLabel, ratingLabel;
    juce::ComboBox kindBox, categoryBox, formatBox, vendorBox, libraryBox, licenceBox, tagBox, platformBox, sourceBox, ratingBox;
    juce::ToggleButton favouritesOnly, openOnly;
    juce::TextButton clearButton { "Clear filters" };
    juce::ListBox listBox;
    juce::TextEditor detail;

    juce::ToggleButton favouriteToggle;
    juce::ComboBox ratingEdit;
    juce::TextEditor tagsEdit, notesEdit;
    juce::TextButton addToPatchButton { "Add to patch" };

    juce::TextButton openPageButton { "Open page" }, checkButton { "Check latest release" }, installButton { "Download and install" },
                     discoverButton { "Discover on GitHub" };
    juce::ComboBox assetBox;
    double progressValue = 0.0;
    juce::ProgressBar progressBar;
    juce::Label statusLabel;

    std::vector<AssetChoice> choices;
    std::shared_ptr<std::atomic<bool>> cancelFlag = std::make_shared<std::atomic<bool>> (false);
    std::shared_ptr<std::atomic<double>> progressShared = std::make_shared<std::atomic<double>> (0.0);
    bool busy = false;

    //==========================================================================
    static juce::String selectedText (const juce::ComboBox& b) { return b.getSelectedId() <= 1 ? juce::String() : b.getText(); }

    Filter currentFilter() const
    {
        Filter f;
        f.search = searchBox.getText().trim();
        const int kindId = kindBox.getSelectedId();
        f.kind = kindId > 1 ? kindId - 2 : -1;
        f.category = selectedText (categoryBox);
        f.format = selectedText (formatBox);
        f.vendor = selectedText (vendorBox);
        f.library = selectedText (libraryBox);
        f.licence = selectedText (licenceBox);
        f.tag = selectedText (tagBox);
        f.platform = indexMode ? (platformBox.getSelectedId() == 2 ? thisPlatform()
                                  : platformBox.getSelectedId() > 3 ? allPlatforms()[platformBox.getSelectedId() - 4] : juce::String()) : juce::String();
        f.source = selectedText (sourceBox);
        f.favouritesOnly = favouritesOnly.getToggleState();
        f.openOnly = openOnly.getToggleState();
        f.minRating = ratingBox.getSelectedId() > 1 ? ratingBox.getSelectedId() - 1 : 0;
        return f;
    }

    void fillCombo (juce::ComboBox& box, const juce::String& any, const juce::StringArray& values)
    {
        const auto keep = selectedText (box);
        box.clear (juce::dontSendNotification);
        box.addItem (any, 1);
        int id = 2;

        for (const auto& v : values)
            box.addItem (v, id++);

        const auto at = values.indexOf (keep);
        box.setSelectedId (at >= 0 ? at + 2 : 1, juce::dontSendNotification);
    }

    void rebuildFilterOptions()
    {
        updatingUi = true;

        juce::StringArray kindNames { kinds::kindName (kinds::Kind::instrument), kinds::kindName (kinds::Kind::effect), kinds::kindName (kinds::Kind::midiEffect) };
        fillCombo (kindBox, "Any kind", kindNames);
        fillCombo (categoryBox, "Any category", kinds::categoryNames());

        if (indexMode)
        {
            fillCombo (formatBox, "Any format", index.values ([] (const IndexEntry& e) { return e.formats; }));
            fillCombo (vendorBox, "Any vendor", index.values ([] (const IndexEntry& e) { return juce::StringArray (e.vendor); }));
            fillCombo (libraryBox, "Any library", index.values ([] (const IndexEntry& e) { return juce::StringArray (e.library); }));
            fillCombo (licenceBox, "Any licence", index.values ([] (const IndexEntry& e) { return juce::StringArray (e.licence); }));
            fillCombo (tagBox, "Any tag", index.values ([] (const IndexEntry& e) { return e.tags; }));
            fillCombo (sourceBox, "Any source", index.values ([] (const IndexEntry& e) { return juce::StringArray (e.source); }));

            const auto keep = platformBox.getSelectedId();
            platformBox.clear (juce::dontSendNotification);
            platformBox.addItem ("Any system", 1);
            platformBox.addItem ("This system (" + platformLabelOf (thisPlatform()) + ")", 2);
            platformBox.addItem ("---", 3);
            platformBox.setItemEnabled (3, false);
            int id = 4;
            for (const auto& p : allPlatforms()) platformBox.addItem (platformLabelOf (p), id++);
            platformBox.setSelectedId (keep > 0 ? keep : 2, juce::dontSendNotification);
        }
        else
        {
            juce::StringArray formats, vendors, libs, licences;

            for (const auto& r : installed)
            {
                formats.addIfNotAlreadyThere (r.desc.pluginFormatName);
                vendors.addIfNotAlreadyThere (r.desc.manufacturerName);
                libs.addIfNotAlreadyThere (libraryOf (r.desc));
                licences.addIfNotAlreadyThere (r.licence);
            }

            for (auto* a : { &formats, &vendors, &libs, &licences })
            {
                a->removeEmptyStrings();
                a->sort (true);
            }

            fillCombo (formatBox, "Any format", formats);
            fillCombo (vendorBox, "Any vendor", vendors);
            fillCombo (libraryBox, "Any library", libs);
            fillCombo (licenceBox, "Any licence", licences);
            fillCombo (tagBox, "Any tag", catalog.allTags());
        }

        if (ratingBox.getNumItems() == 0)
        {
            ratingBox.addItem ("Any rating", 1);
            for (int i = 1; i <= 5; ++i) ratingBox.addItem (juce::String (i) + "+ stars", i + 1);
            ratingBox.setSelectedId (1, juce::dontSendNotification);
        }

        updatingUi = false;
    }

    static juce::String platformLabelOf (const juce::String& p) { return library::platformLabel (p); }

    //==========================================================================
    void setMode (bool indexOn)
    {
        indexMode = indexOn;
        rebuildFilterOptions();

        for (auto* c : std::initializer_list<juce::Component*> { &platformLabel, &platformBox, &sourceLabel, &sourceBox, &openOnly,
                                                                  &openPageButton, &checkButton, &assetBox, &installButton, &progressBar, &discoverButton })
            c->setVisible (indexOn);

        for (auto* c : std::initializer_list<juce::Component*> { &ratingLabel, &ratingBox, &favouritesOnly, &favouriteToggle, &ratingEdit,
                                                                  &tagsEdit, &notesEdit, &addToPatchButton })
            c->setVisible (! indexOn);

        resized();
        filterChanged();
    }

    void clearFilters()
    {
        updatingUi = true;
        searchBox.clear();

        for (auto* b : { &kindBox, &categoryBox, &formatBox, &vendorBox, &libraryBox, &licenceBox, &tagBox, &sourceBox, &ratingBox })
            b->setSelectedId (1, juce::dontSendNotification);

        platformBox.setSelectedId (1, juce::dontSendNotification);
        favouritesOnly.setToggleState (false, juce::dontSendNotification);
        openOnly.setToggleState (false, juce::dontSendNotification);
        updatingUi = false;
        filterChanged();
    }

    void layoutFilters (juce::Rectangle<int> r)
    {
        const auto place = [&r] (juce::Label& label, juce::ComboBox& box, bool visible)
        {
            if (! visible)
                return;

            label.setBounds (r.removeFromTop (16));
            box.setBounds (r.removeFromTop (24));
            r.removeFromTop (4);
        };

        place (kindLabel, kindBox, true);
        place (categoryLabel, categoryBox, true);
        place (formatLabel, formatBox, true);
        place (vendorLabel, vendorBox, true);
        place (libraryLabel, libraryBox, true);
        place (licenceLabel, licenceBox, true);
        place (tagLabel, tagBox, true);
        place (platformLabel, platformBox, indexMode);
        place (sourceLabel, sourceBox, indexMode);
        place (ratingLabel, ratingBox, ! indexMode);

        r.removeFromTop (4);
        favouritesOnly.setBounds (r.removeFromTop (24));
        openOnly.setBounds (favouritesOnly.getBounds());
        r.removeFromTop (6);
        clearButton.setBounds (r.removeFromTop (26));
    }

    void layoutDetails (juce::Rectangle<int> r)
    {
        if (indexMode)
        {
            auto bottom = r.removeFromBottom (150);
            detail.setBounds (r);
            bottom.removeFromTop (6);
            auto row = bottom.removeFromTop (26);
            openPageButton.setBounds (row.removeFromLeft (row.getWidth() / 2 - 3));
            row.removeFromLeft (6);
            checkButton.setBounds (row);
            bottom.removeFromTop (6);
            assetBox.setBounds (bottom.removeFromTop (26));
            bottom.removeFromTop (6);
            installButton.setBounds (bottom.removeFromTop (28));
            bottom.removeFromTop (6);
            progressBar.setBounds (bottom.removeFromTop (18));
        }
        else
        {
            auto bottom = r.removeFromBottom (250);
            detail.setBounds (r);
            bottom.removeFromTop (6);
            auto row = bottom.removeFromTop (26);
            favouriteToggle.setBounds (row.removeFromLeft (110));
            ratingEdit.setBounds (row);
            bottom.removeFromTop (6);
            tagsEdit.setBounds (bottom.removeFromTop (26));
            bottom.removeFromTop (6);
            addToPatchButton.setBounds (bottom.removeFromBottom (28));
            bottom.removeFromBottom (6);
            notesEdit.setBounds (bottom);
        }
    }

    //==========================================================================
    void rebuildInstalled()
    {
        installed.clear();

        for (const auto& d : proc.knownPlugins.getTypes())
        {
            Row row;
            row.desc = d;
            row.meta = catalog.get (d);

            // The licence is known when the plugin matches an index entry by name or library.
            for (const auto& e : index.all())
                if (e.name.equalsIgnoreCase (d.name) || (e.library.isNotEmpty() && e.library.equalsIgnoreCase (libraryOf (d))))
                {
                    row.licence = e.licence;
                    break;
                }

            installed.push_back (std::move (row));
        }

        // The native modules, and the ones saved from groups, are searched like plugins.
        auto addModuleRow = [this] (const juce::String& name, const juce::String& family, const juce::String& blurb, const juce::String& identifier, bool generator)
        {
            Row row;
            row.desc.name = name;
            row.desc.descriptiveName = blurb;
            row.desc.manufacturerName = "Ultrapatcher";
            row.desc.category = family;
            row.desc.pluginFormatName = "Module";
            row.desc.fileOrIdentifier = identifier;
            row.desc.uniqueId = row.desc.deprecatedUid = identifier.hashCode();
            row.desc.isInstrument = generator;
            row.meta = catalog.get (row.desc);
            installed.push_back (std::move (row));
        };

        for (int t = 0; t < ModuleProcessor::numTypes; ++t)
        {
            const auto& info = ModuleProcessor::info ((ModuleProcessor::Type) t);
            addModuleRow (info.name, info.family, info.blurb, "mod." + juce::String (info.id),
                          t == ModuleProcessor::oscillator || t == ModuleProcessor::noise);
        }

        {
            int count = 0;
            const auto* list = ModuleProcessor::composites (count);

            for (int i = 0; i < count; ++i)
                addModuleRow (list[i].name, "Built from modules", list[i].blurb, "comp:" + juce::String (i), false);
        }

        for (const auto& f : proc.getModulesFolder().findChildFiles (juce::File::findFiles, false, "*.upmodule"))
            addModuleRow (f.getFileNameWithoutExtension(), "My modules", "A module you saved from a group of nodes.", "file:" + f.getFullPathName(), false);

        std::stable_sort (installed.begin(), installed.end(), [] (const Row& a, const Row& b)
        {
            if (a.meta.favourite != b.meta.favourite) return a.meta.favourite;
            return a.desc.name.compareNatural (b.desc.name, false) < 0;
        });
    }

    void changeListenerCallback (juce::ChangeBroadcaster*) override
    {
        if (indexMode || proc.isScanning())
            return;

        rebuildInstalled();
        rebuildFilterOptions();
        filterChanged();
    }

    void filterChanged()
    {
        if (updatingUi)
            return;

        const auto f = currentFilter();
        const auto previous = selectedKey();

        shownInstalled.clear();
        shownIndex.clear();

        if (indexMode)
        {
            std::vector<const IndexEntry*> list;

            for (const auto& e : index.all())
                if (matchesIndex (e, f))
                    list.push_back (&e);

            std::stable_sort (list.begin(), list.end(), [] (const IndexEntry* a, const IndexEntry* b) { return a->stars > b->stars; });

            for (auto* e : list)
                shownIndex.push_back (e->id);
        }
        else
        {
            for (size_t i = 0; i < installed.size(); ++i)
                if (matchesInstalled (installed[i].desc, installed[i].meta, installed[i].licence, f))
                    shownInstalled.push_back ((int) i);
        }

        listBox.updateContent();
        listBox.repaint();

        // keep the selection if it is still shown
        int row = -1;

        for (int i = 0; i < getNumRows(); ++i)
            if (keyForRow (i) == previous)
                row = i;

        listBox.selectRow (row >= 0 ? row : (getNumRows() > 0 ? 0 : -1));
        selectedRowsChanged (listBox.getSelectedRow());

        statusLabel.setText (juce::String (getNumRows()) + (indexMode ? " of " + juce::String ((int) index.all().size()) + " open-source plugins"
                                                                       : " of " + juce::String ((int) installed.size()) + " installed plugins"),
                             juce::dontSendNotification);
    }

    juce::String keyForRow (int row) const
    {
        if (indexMode)
            return juce::isPositiveAndBelow (row, (int) shownIndex.size()) ? shownIndex[(size_t) row] : juce::String();

        return juce::isPositiveAndBelow (row, (int) shownInstalled.size()) ? Catalog::keyFor (installed[(size_t) shownInstalled[(size_t) row]].desc) : juce::String();
    }

    juce::String selectedKey() const { return keyForRow (listBox.getSelectedRow()); }

    IndexEntry* selectedEntry()
    {
        return indexMode ? index.find (selectedKey()) : nullptr;
    }

    Row* selectedInstalled()
    {
        const int row = listBox.getSelectedRow();

        if (indexMode || ! juce::isPositiveAndBelow (row, (int) shownInstalled.size()))
            return nullptr;

        return &installed[(size_t) shownInstalled[(size_t) row]];
    }

    //==========================================================================
    int getNumRows() override { return indexMode ? (int) shownIndex.size() : (int) shownInstalled.size(); }

    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
    {
        if (row < 0 || row >= getNumRows())
            return;

        if (selected)
        {
            g.setColour (theme::pal().selection.withAlpha (0.45f));
            g.fillRect (0, 0, w, h);
        }

        g.setColour (theme::pal().text);
        auto area = juce::Rectangle<int> (8, 3, w - 16, h - 6);

        if (indexMode)
        {
            const auto* e = index.find (shownIndex[(size_t) row]);

            if (e == nullptr)
                return;

            g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
            g.drawText (e->name, area.removeFromTop (20), juce::Justification::centredLeft, true);
            g.setFont (juce::FontOptions (12.0f));
            g.setColour (theme::pal().text.withAlpha (0.7f));
            g.drawText (e->formats.joinIntoString (", ") + "  |  " + e->kind + "  |  " + e->category + "  |  "
                            + (e->licence.isNotEmpty() ? e->licence : "licence unknown")
                            + (e->stars > 0 ? "  |  " + juce::String (e->stars) + " stars" : juce::String()),
                        area, juce::Justification::centredLeft, true);
        }
        else
        {
            const auto& r = installed[(size_t) shownInstalled[(size_t) row]];
            const auto info = kinds::classify (r.desc);

            g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
            auto title = area.removeFromTop (20);

            if (r.meta.rating > 0)
            {
                g.drawText (stars (r.meta.rating), title.removeFromRight (90), juce::Justification::centredRight);
            }

            g.drawText ((r.meta.favourite ? juce::String (juce::CharPointer_UTF8 ("\xe2\x99\xa5 ")) : juce::String()) + r.desc.name,
                        title, juce::Justification::centredLeft, true);

            g.setFont (juce::FontOptions (12.0f));
            g.setColour (theme::pal().text.withAlpha (0.7f));
            g.drawText (r.desc.pluginFormatName + "  |  " + kinds::kindName (info.kind) + "  |  " + info.category + "  |  "
                            + libraryOf (r.desc)
                            + (r.meta.tags.isEmpty() ? juce::String() : "  |  " + r.meta.tags.joinIntoString (", ")),
                        area, juce::Justification::centredLeft, true);
        }
    }

    void selectedRowsChanged (int) override
    {
        updatingUi = true;

        if (indexMode)
        {
            const auto* e = selectedEntry();
            detail.setText (e != nullptr ? describe (*e) : juce::String(), false);
            fillAssets (e);
        }
        else if (auto* r = selectedInstalled())
        {
            detail.setText (describe (*r), false);
            favouriteToggle.setToggleState (r->meta.favourite, juce::dontSendNotification);
            ratingEdit.setSelectedId (r->meta.rating + 1, juce::dontSendNotification);
            tagsEdit.setText (r->meta.tags.joinIntoString (", "), false);
            notesEdit.setText (r->meta.notes, false);
        }
        else
        {
            detail.clear();
        }

        updatingUi = false;
        updateButtons();
    }

    juce::String describe (const Row& r) const
    {
        const auto info = kinds::classify (r.desc);
        juce::String t;
        t << r.desc.name << "\n\n"
          << "Format: " << r.desc.pluginFormatName << "\n"
          << "Kind: " << kinds::kindName (info.kind) << "\n"
          << "Category: " << info.category << "\n"
          << "Vendor: " << (r.desc.manufacturerName.isNotEmpty() ? r.desc.manufacturerName : "unknown") << "\n"
          << "Library: " << libraryOf (r.desc) << "\n"
          << "Version: " << (r.desc.version.isNotEmpty() ? r.desc.version : "unknown") << "\n"
          << "Audio in/out: " << r.desc.numInputChannels << " / " << r.desc.numOutputChannels
          << (info.sidechain ? " (sidechain)" : "") << (info.multiOut ? " (multi-out)" : "") << "\n"
          << "Licence: " << (r.licence.isNotEmpty() ? r.licence : "unknown") << "\n\n"
          << r.desc.fileOrIdentifier;
        return t;
    }

    juce::String describe (const IndexEntry& e) const
    {
        juce::String t;
        t << e.name << "\n\n" << e.description << "\n\n"
          << "Vendor: " << e.vendor << "\n"
          << "Library: " << e.library << "\n"
          << "Kind: " << e.kind << ", " << e.category << "\n"
          << "Formats: " << e.formats.joinIntoString (", ") << "\n"
          << "Runs on: " << (e.platforms.isEmpty() ? juce::String ("unknown") : platformsText (e.platforms)) << "\n"
          << "Licence: " << (e.licence.isNotEmpty() ? e.licence : "unknown") << (e.openLicence() ? " (open source)" : "") << "\n"
          << "Source: " << e.source << "\n";

        if (e.repo.isNotEmpty())
            t << "Repository: github.com/" << e.repo << "\n";

        if (e.stars > 0)       t << "Stars: " << e.stars << "\n";
        if (e.updated.isNotEmpty()) t << "Last push: " << e.updated << "\n";

        if (e.release.tag.isNotEmpty())
            t << "\nLatest release: " << e.release.tag << " (" << e.release.published << "), "
              << (int) e.release.assets.size() << " files\n";
        else if (e.refreshed)
            t << "\nNo releases on GitHub. Use Open page.\n";
        else if (e.repo.isNotEmpty())
            t << "\nUse \"Check latest release\" to see downloads.\n";

        return t;
    }

    static juce::String platformsText (const juce::StringArray& p)
    {
        juce::StringArray names;
        for (const auto& x : p) names.add (library::platformLabel (x));
        return names.joinIntoString (", ");
    }

    //==========================================================================
    void commitMeta()
    {
        if (updatingUi)
            return;

        auto* r = selectedInstalled();

        if (r == nullptr)
            return;

        r->meta.favourite = favouriteToggle.getToggleState();
        r->meta.rating = juce::jmax (0, ratingEdit.getSelectedId() - 1);
        r->meta.tags.clear();

        for (auto t : juce::StringArray::fromTokens (tagsEdit.getText(), ",", ""))
            if (t.trim().isNotEmpty())
                r->meta.tags.addIfNotAlreadyThere (t.trim(), true);

        r->meta.notes = notesEdit.getText().trim();
        catalog.set (r->desc, r->meta);

        // tag list and ordering may have changed
        const auto key = Catalog::keyFor (r->desc);
        rebuildFilterOptions();
        std::stable_sort (installed.begin(), installed.end(), [] (const Row& a, const Row& b)
        {
            if (a.meta.favourite != b.meta.favourite) return a.meta.favourite;
            return a.desc.name.compareNatural (b.desc.name, false) < 0;
        });

        filterChanged();

        for (int i = 0; i < getNumRows(); ++i)
            if (keyForRow (i) == key)
                listBox.selectRow (i);
    }

    void addSelectedToPatch()
    {
        if (auto* r = selectedInstalled())
        {
            if (r->desc.pluginFormatName != "Module")
                proc.addPlugin (r->desc);
            else if (r->desc.fileOrIdentifier.startsWith ("comp:"))
                proc.addFactoryModule (r->desc.fileOrIdentifier.fromFirstOccurrenceOf ("comp:", false, false).getIntValue());
            else if (r->desc.fileOrIdentifier.startsWith ("file:"))
                proc.addSavedModule (juce::File (r->desc.fileOrIdentifier.fromFirstOccurrenceOf ("file:", false, false)));
            else
                proc.addBuiltIn (r->desc.fileOrIdentifier);
        }
    }

    //==========================================================================
    void fillAssets (const IndexEntry* e)
    {
        choices.clear();
        assetBox.clear (juce::dontSendNotification);

        if (e != nullptr && ! e->release.assets.empty())
        {
            juce::StringArray wanted;

            for (const auto& f : e->formats)
                if (hostableFormats().contains (f))
                    wanted.add (f);

            choices = chooseAssets (e->release, wanted.isEmpty() ? hostableFormats() : wanted, thisPlatform(), isArm());
            int id = 1;

            for (const auto& c : choices)
                assetBox.addItem (c.asset.name + "  (" + formatBytes (c.asset.size) + ", " + c.note + ")", id++);

            if (! choices.empty())
                assetBox.setSelectedId (1, juce::dontSendNotification);
            else
                assetBox.setTextWhenNothingSelected ("No download for " + platformLabelOf (thisPlatform()));
        }
        else
        {
            assetBox.setTextWhenNothingSelected (e != nullptr && e->repo.isNotEmpty() ? "Check the latest release first" : "No GitHub release for this entry");
        }
    }

    const AssetChoice* selectedChoice() const
    {
        const int i = assetBox.getSelectedId() - 1;
        return juce::isPositiveAndBelow (i, (int) choices.size()) ? &choices[(size_t) i] : nullptr;
    }

    void updateButtons()
    {
        const auto* e = indexMode ? index.find (selectedKey()) : nullptr;
        const auto* c = selectedChoice();

        addToPatchButton.setEnabled (selectedInstalled() != nullptr);
        openPageButton.setEnabled (e != nullptr && e->pageUrl().isNotEmpty());
        checkButton.setEnabled (e != nullptr && e->repo.isNotEmpty() && ! busy);
        installButton.setButtonText (busy ? "Cancel" : "Download and install");
        installButton.setEnabled (busy || (e != nullptr && c != nullptr && c->installable && e->openLicence()));
        installButton.setTooltip (e != nullptr && ! e->openLicence() ? "One-click install is only for open-source licences. Use Open page." : juce::String());
        discoverButton.setEnabled (! busy);
    }

    void setStatus (const juce::String& s) { statusLabel.setText (s, juce::dontSendNotification); }

    void checkRelease()
    {
        auto* e = selectedEntry();

        if (e == nullptr || busy)
            return;

        busy = true;
        updateButtons();
        setStatus ("Asking GitHub about " + e->name + "...");

        juce::Component::SafePointer<LibraryComponent> safe (this);
        auto copy = *e;

        juce::Thread::launch ([safe, copy]() mutable
        {
            const auto error = refreshEntry (copy);

            juce::MessageManager::callAsync ([safe, copy, error]
            {
                if (safe == nullptr)
                    return;

                safe->busy = false;

                if (error.isEmpty())
                {
                    safe->index.put (copy);
                    safe->index.save();
                    safe->selectedRowsChanged (safe->listBox.getSelectedRow());
                    safe->setStatus ("Updated " + copy.name + " from GitHub");
                }
                else
                {
                    safe->setStatus (error);
                }

                safe->updateButtons();
            });
        });
    }

    void discoverNew()
    {
        if (busy)
            return;

        busy = true;
        updateButtons();
        setStatus ("Searching GitHub topics (clap-plugin, lv2-plugin, ladspa-plugins, vst3-plugin)...");

        juce::Component::SafePointer<LibraryComponent> safe (this);
        auto copy = index;

        juce::Thread::launch ([safe, copy]() mutable
        {
            juce::StringArray names;
            const auto error = discover (copy, names);

            juce::MessageManager::callAsync ([safe, copy, names, error]() mutable
            {
                if (safe == nullptr)
                    return;

                safe->busy = false;
                safe->index = std::move (copy);
                safe->rebuildFilterOptions();
                safe->filterChanged();
                safe->setStatus (error.isNotEmpty() ? error + (names.isEmpty() ? juce::String() : " (" + juce::String (names.size()) + " found before that)")
                                                    : juce::String (names.size()) + " new open-source plugins added");
                safe->updateButtons();
            });
        });
    }

    void installOrCancel()
    {
        if (busy)
        {
            *cancelFlag = true;
            return;
        }

        auto* e = selectedEntry();
        const auto* c = selectedChoice();

        if (e == nullptr || c == nullptr || ! c->installable || ! e->openLicence())
            return;

        // Where the plugins will go, for the confirmation.
        const auto choice = *c;
        const auto entry = *e;

        juce::StringArray extensions;
        bool ladspa = false;

        for (const auto& f : entry.formats.isEmpty() ? hostableFormats() : entry.formats)
        {
            if (! hostableFormats().contains (f))
                continue;

            if (f == "LADSPA") ladspa = true;
            else extensions.addIfNotAlreadyThere (extensionFor (f));
        }

        juce::StringArray folders;
        if (! choice.isInstaller)
        for (const auto& ext : extensions) folders.addIfNotAlreadyThere (userFolderFor (ext, thisPlatform()).getFullPathName());
        if (ladspa && ! choice.isInstaller) folders.addIfNotAlreadyThere (userFolderFor (".ladspa", thisPlatform()).getFullPathName());

        const auto installerKind = installerKindFor (juce::File (choice.asset.name));
        const auto what = choice.isInstaller
            ? juce::String ("\n\nThis is an installer program. It is run for you after the download")
                  + (thisPlatform() == "windows" ? (installerKind == InstallerKind::exe ? ", showing its own screens." : ", without its screens where it supports that. Windows may ask for permission first.")
                                                 : ". macOS asks for your password.")
                  + "\nIt can install files anywhere on your computer."
            : "\n\nPlugins in it will be copied to:\n" + folders.joinIntoString ("\n");

        juce::Component::SafePointer<LibraryComponent> safe (this);

        juce::NativeMessageBox::showAsync (
            juce::MessageBoxOptions()
                .withIconType (juce::MessageBoxIconType::QuestionIcon)
                .withTitle ("Install " + entry.name + "?")
                .withMessage ("Download " + choice.asset.name + " (" + formatBytes (choice.asset.size) + ") from\n" + choice.asset.url
                              + "\n\nLicence: " + entry.licence + what
                              + "\n\nOnly install software you trust.")
                .withButton ("Install")
                .withButton ("Cancel"),
            [safe, entry, choice, extensions, ladspa] (int result)
            {
                if (safe != nullptr && result == 0)
                    safe->runInstall (entry, choice, extensions, ladspa);
            });
    }

    void runInstall (const IndexEntry& entry, const AssetChoice& choice, const juce::StringArray& extensions, bool ladspa)
    {
        busy = true;
        *cancelFlag = false;
        progressShared->store (0.0);
        updateButtons();
        setStatus ("Downloading " + choice.asset.name + "...");
        startTimer (150);

        juce::Component::SafePointer<LibraryComponent> safe (this);
        auto cancel = cancelFlag;
        auto progress = progressShared;
        const auto os = thisPlatform();
        const auto asset = choice.asset;
        const auto name = entry.name;

        juce::Thread::launch ([safe, cancel, progress, os, asset, name, extensions, ladspa]
        {
            const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory)
                                  .getChildFile ("ultrapatcher-" + juce::String::toHexString (asset.name.hashCode64()) + "-" + sanitiseFileName (asset.name));

            auto error = downloadAsset (asset, file, [cancel, progress] (double p) { progress->store (p); return ! cancel->load(); });
            InstallResult result;

            const bool isInstaller = canRunInstaller (asset.name, os);
            bool wizard = false;

            if (error.isEmpty() && isInstaller)
            {
                error = runInstaller (file, wizard);
                result.installed.add (asset.name);
            }
            else if (error.isEmpty())
            {
                result = installArchive (file, extensions, [os] (const juce::String& ext) { return userFolderFor (ext, os); }, ladspa);
                error = result.error;
            }

            file.deleteFile();

            juce::MessageManager::callAsync ([safe, error, result, name, isInstaller, wizard]
            {
                if (safe == nullptr)
                    return;

                safe->busy = false;
                safe->stopTimer();
                safe->progressValue = 0.0;
                safe->updateButtons();

                if (error.isNotEmpty())
                {
                    safe->setStatus (error);
                    return;
                }

                safe->setStatus (isInstaller ? (wizard ? "The installer for " + name + " has finished or was left open. Scanning..."
                                                       : "Installed " + name + ". Scanning...")
                                             : "Installed " + name + " (" + juce::String (result.installed.size()) + " files). Scanning...");
                safe->proc.startScan();
            });
        });
    }

    void timerCallback() override
    {
        progressValue = progressShared->load();
        repaint (progressBar.getBounds());
    }

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LibraryComponent)
};

//==============================================================================
class LibraryWindow final : public juce::DocumentWindow
{
public:
    LibraryWindow (UltrapatcherProcessor& p, std::function<void()> onClose, const juce::String& search = {})
        : juce::DocumentWindow ("Plugin library", theme::pal().face, juce::DocumentWindow::closeButton, false),
          onCloseFn (std::move (onClose))
    {
        setUsingNativeTitleBar (false);
        setTitleBarHeight (22);
        setContentOwned (new LibraryComponent (p), true);
        setResizable (true, true);
        setResizeLimits (820, 520, 2400, 1600);
        centreWithSize (getWidth(), getHeight());
        addToDesktop();
        setVisible (true);

        if (search.isNotEmpty())
            if (auto* c = content())
            {
                c->showIndex (true);
                c->setSearch (search);
            }
    }

    void lookAndFeelChanged() override
    {
        juce::DocumentWindow::lookAndFeelChanged();
        setBackgroundColour (theme::pal().face);
    }

    void closeButtonPressed() override { if (onCloseFn) onCloseFn(); }

    LibraryComponent* content() { return dynamic_cast<LibraryComponent*> (getContentComponent()); }

private:
    std::function<void()> onCloseFn;
};
}

std::unique_ptr<juce::DocumentWindow> openLibraryWindow (UltrapatcherProcessor& p, std::function<void()> onClose, const juce::String& search)
{
    return std::make_unique<LibraryWindow> (p, std::move (onClose), search);
}
