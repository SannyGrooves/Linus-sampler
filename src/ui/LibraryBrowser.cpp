#include "ui/LibraryBrowser.h"

#include <algorithm>
#include <set>

namespace linus::ui
{

juce::Colour categoryColour (Category c)
{
    static const juce::uint32 argb[kNumCategories] =
    {
        0xffd9d2bf,   // Piano
        0xffeedd82,   // Mallets & Bells
        0xffe8964f,   // Keys & Organ
        0xffd9734e,   // Guitar & Plucked
        0xffc4574f,   // Bass
        0xffc75f86,   // Strings
        0xffb06fc2,   // Choir & Voice
        0xffd19a3a,   // Brass
        0xff8fbf5a,   // Woodwinds
        0xff4fc3d9,   // Synth Lead
        0xff6f9be8,   // Synth Pad
        0xff8b7be8,   // Synth FX
        0xff5fbf95,   // World
        0xffa3a65a,   // Percussion
        0xff3fb8af,   // Drums & Kits
        0xff9aa5b1,   // Sound Effects
        0xff6b737c    // Other
    };
    const int i = (int) c;
    return juce::Colour (juce::isPositiveAndBelow (i, kNumCategories) ? argb[i] : 0xff6b737c);
}

namespace
{
juce::String sizeText (juce::int64 bytes)
{
    if (bytes <= 0) return "-";
    if (bytes < 1024 * 1024) return juce::String (juce::jmax (1, juce::roundToInt ((double) bytes / 1024.0))) + " KB";
    if (bytes < (juce::int64) 1024 * 1024 * 1024) return juce::String ((double) bytes / (1024.0 * 1024.0), 1) + " MB";
    return juce::String ((double) bytes / (1024.0 * 1024.0 * 1024.0), 2) + " GB";
}

juce::String presetText (const LibraryInstrument& in)
{
    return in.bank >= 0 && in.program >= 0 ? juce::String (in.bank) + ":" + juce::String (in.program).paddedLeft ('0', 3) : juce::String ("-");
}

juce::String channelLabel (int ch) { return juce::String (ch + 1).paddedLeft ('0', 2); }

bool isImportable (const juce::File& f) { return f.isDirectory() || f.hasFileExtension ("sfz;sf2"); }

juce::Colour formatColour (const juce::String& family)
{
    const auto fam = family.toUpperCase();
    return fam == "GIG" ? juce::Colour (0xffe9c27a) : fam == "SFZ" ? juce::Colour (0xff7fd1c9) : juce::Colour (0xffb9a7f0);
}

void drawDot (juce::Graphics& g, juce::Colour c, float cx, float cy, float radius)
{
    g.setColour (c);
    g.fillEllipse (cx - radius, cy - radius, radius * 2.0f, radius * 2.0f);
}

void drawWell (juce::Graphics& g, juce::Rectangle<float> r)
{
    g.setColour (colours::well);
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (juce::Colours::black);
    g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
}
} // namespace

// ------------------------------------------------------------------------------------------------
// List models
// ------------------------------------------------------------------------------------------------

/** "All instruments" and every category, with counts and a bar for each category's share. */
struct LibraryBrowserDialog::CategoryModel final : public juce::ListBoxModel
{
    explicit CategoryModel (LibraryBrowserDialog& d) : o (d) {}
    int getNumRows() override { return kNumCategories + 1; }

    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
    {
        const bool allRow = row == 0;
        const auto cat = categoryAt (row - 1);
        const int n = allRow ? o.totalShown : o.counts[(size_t) (row - 1)];
        if (selected)
        {
            g.setColour (colours::selected);
            g.fillRoundedRectangle (3.0f, 1.0f, (float) w - 6.0f, (float) h - 2.0f, 4.0f);
            g.setColour (colours::amberDim);
            g.drawRoundedRectangle (3.5f, 1.5f, (float) w - 7.0f, (float) h - 3.0f, 4.0f, 1.0f);
        }
        auto r = juce::Rectangle<int> (0, 0, w, h).reduced (12, 0);
        if (allRow)
        {
            g.setColour (colours::dim);
            for (int i = 0; i < 4; ++i)
                g.fillRoundedRectangle ((float) r.getX() + (float) (i % 2) * 5.0f, (float) h * 0.5f - 5.0f + (float) (i / 2) * 5.0f, 4.0f, 4.0f, 1.0f);
        }
        else drawDot (g, categoryColour (cat).withMultipliedAlpha (n > 0 ? 1.0f : 0.35f), (float) r.getX() + 4.5f, (float) h * 0.5f, 4.5f);
        r.removeFromLeft (20);
        auto countArea = r.removeFromRight (44);
        g.setFont (allRow ? Fonts::semibold (13.0f) : Fonts::body (13.0f));
        g.setColour (allRow || n > 0 ? colours::text : colours::faint);
        g.drawText (allRow ? juce::String ("All instruments") : categoryName (cat), r, juce::Justification::centredLeft, true);
        g.setFont (Fonts::body (11.5f));
        g.setColour (selected ? colours::amber : colours::faint);
        g.drawText (juce::String (n), countArea, juce::Justification::centredRight);
        if (! allRow && n > 0 && o.maxCount > 0)
        {
            g.setColour (categoryColour (cat).withAlpha (0.5f));
            g.fillRoundedRectangle ((float) r.getX(), (float) h - 5.0f, (float) (r.getWidth() + 44) * (float) n / (float) o.maxCount, 2.0f, 1.0f);
        }
    }

    void selectedRowsChanged (int row) override { o.setCategoryFilter (row <= 0 ? -1 : row - 1); }
    LibraryBrowserDialog& o;
};

/** The instrument table. */
struct LibraryBrowserDialog::TableModel final : public juce::TableListBoxModel
{
    explicit TableModel (LibraryBrowserDialog& d) : o (d) {}
    int getNumRows() override { return (int) o.rows.size(); }

    void paintRowBackground (juce::Graphics& g, int row, int w, int h, bool selected) override
    {
        if (selected)
        {
            g.setColour (colours::selected);
            g.fillRect (0, 0, w, h);
            g.setColour (colours::amber);
            g.fillRect (0, 0, 2, h);
        }
        else if (row % 2 == 1)
        {
            g.setColour (juce::Colour (0xff1f2428));
            g.fillRect (0, 0, w, h);
        }
    }

    void paintCell (juce::Graphics& g, int row, int col, int w, int h, bool) override
    {
        if (! juce::isPositiveAndBelow (row, (int) o.rows.size())) return;
        const auto& in = o.rows[(size_t) row];
        auto r = juce::Rectangle<int> (0, 0, w, h).reduced (6, 0);
        g.setFont (Fonts::body (12.5f));
        g.setColour (colours::dim);
        auto just = juce::Justification::centredLeft;
        juce::String text;
        switch (col)
        {
            case colName:
                g.setFont (Fonts::body (13.0f));
                g.setColour (in.file.existsAsFile() ? colours::text : colours::red);
                text = in.name;
                break;
            case colCategory:
                drawDot (g, categoryColour (in.category), (float) r.getX() + 4.0f, (float) h * 0.5f, 3.5f);
                r.removeFromLeft (14);
                g.setColour (colours::text.withAlpha (0.85f));
                text = categoryName (in.category) + (in.categoryManual ? " *" : "");
                break;
            case colFormat:
            {
                const auto c = formatColour (in.formatFamily);
                auto badge = r.removeFromLeft (36).toFloat().withSizeKeepingCentre (34.0f, 16.0f);
                g.setColour (c.withAlpha (0.45f));
                g.drawRoundedRectangle (badge, 3.0f, 1.0f);
                g.setColour (c);
                g.setFont (Fonts::body (9.5f));
                g.drawText (in.formatFamily.toUpperCase(), badge, juce::Justification::centred);
                return;
            }
            case colPreset: text = presetText (in); break;
            case colFolder: text = in.directory; break;
            case colFile:   text = in.file.getFileName(); break;
            case colSize:   text = sizeText (in.size); just = juce::Justification::centredRight; break;
            case colAdded:  text = in.created.formatted ("%Y-%m-%d"); break;
            default: break;
        }
        g.drawText (text, r, just, true);
    }

    juce::String getCellTooltip (int row, int col) override
    {
        if (! juce::isPositiveAndBelow (row, (int) o.rows.size())) return {};
        const auto& in = o.rows[(size_t) row];
        if (col == colCategory) return in.categoryManual ? "Category set by hand (*)" : "Automatic: " + in.categoryReason;
        juce::String t = in.file.getFullPathName();
        if (! in.file.existsAsFile()) t << "\nThe file is missing.";
        return t;
    }

    void sortOrderChanged (int col, bool forwards) override
    {
        o.sortColumn = col;
        o.sortForwards = forwards;
        o.applyFilter();
    }
    void selectedRowsChanged (int) override { o.selectionChanged(); }
    void cellDoubleClicked (int row, int, const juce::MouseEvent&) override { o.loadRow (row, false); }
    void cellClicked (int row, int, const juce::MouseEvent& e) override { if (e.mods.isPopupMenu()) o.showRowMenu (row); }
    void returnKeyPressed (int row) override { o.loadRow (row, false); }
    void deleteKeyPressed (int) override { o.removeSelected(); }
    juce::var getDragSourceDescription (const juce::SparseSet<int>& selection) override
    {
        if (selection.size() != 1 || ! juce::isPositiveAndBelow (selection[0], (int) o.rows.size())) return {};
        return "instrument:" + juce::String (o.rows[(size_t) selection[0]].id);
    }
    LibraryBrowserDialog& o;
};

/** Folders and files waiting to be imported. */
struct LibraryBrowserDialog::SourceModel final : public juce::ListBoxModel
{
    explicit SourceModel (LibraryBrowserDialog& d) : o (d) {}
    int getNumRows() override { return o.sources.size(); }

    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
    {
        if (! juce::isPositiveAndBelow (row, o.sources.size())) return;
        const auto f = o.sources[row];
        const bool dir = f.isDirectory(), exists = dir || f.existsAsFile();
        if (selected)
        {
            g.setColour (colours::selected);
            g.fillRoundedRectangle (3.0f, 1.0f, (float) w - 6.0f, (float) h - 2.0f, 4.0f);
        }
        auto icon = juce::Rectangle<float> (14.0f, (float) h * 0.5f - 6.0f, 16.0f, 12.0f);
        if (dir)
        {
            g.setColour (colours::amber.withAlpha (0.85f));
            g.drawRoundedRectangle (icon, 2.0f, 1.3f);
            g.fillRoundedRectangle (icon.getX(), icon.getY() - 2.5f, 7.0f, 3.0f, 1.0f);
        }
        else
        {
            g.setColour (formatColour (f.getFileExtension().substring (1)));
            g.drawRoundedRectangle (icon.withSizeKeepingCentre (11.0f, 14.0f), 1.5f, 1.3f);
        }
        auto r = juce::Rectangle<int> (40, 0, w - 50, h);
        auto right = r.removeFromRight (90);
        g.setFont (Fonts::body (13.0f));
        g.setColour (exists ? colours::text : colours::red);
        g.drawText (f.getFileName().isNotEmpty() ? f.getFileName() : f.getFullPathName(), r.removeFromTop (h / 2 + 2).withTrimmedTop (2),
                    juce::Justification::bottomLeft, true);
        g.setFont (Fonts::body (11.0f));
        g.setColour (colours::faint);
        g.drawText (f.getParentDirectory().getFullPathName(), r, juce::Justification::topLeft, true);
        g.drawText (! exists ? juce::String ("missing") : dir ? juce::String ("folder") : sizeText (f.getSize()), right, juce::Justification::centredRight);
    }

    void selectedRowsChanged (int) override { o.updateImportControls(); }
    void deleteKeyPressed (int) override { o.removeSelectedSources(); }
    LibraryBrowserDialog& o;
};

// ------------------------------------------------------------------------------------------------
// Dialog
// ------------------------------------------------------------------------------------------------

LibraryBrowserDialog::LibraryBrowserDialog (UiContext& c, int startPage, InstrumentLibrary* library)
    : Overlay ("Library browser", 1180, 780), ctx (c), lib (library != nullptr ? *library : c.services().library())
{
    const char* names[] = { "Browse", "Bulk import" };
    for (int i = 0; i < 2; ++i)
    {
        pageButtons[i].setButtonText (names[i]);
        pageButtons[i].setClickingTogglesState (false);
        pageButtons[i].setColour (juce::TextButton::buttonOnColourId, colours::selected);
        pageButtons[i].setColour (juce::TextButton::textColourOnId, colours::amber);
        pageButtons[i].onClick = [this, i] { setPage (i); };
        addAndMakeVisible (pageButtons[i]);
    }
    pageButtons[importPage].setTooltip ("Add many folders and .sfz / .sf2 files at once, sorted into categories");

    // ---- Browse page
    search.setTextToShowWhenEmpty ("Search names, files, folders, products", colours::faint);
    search.setFont (Fonts::body (13.0f));
    search.addListener (this);
    formatFilter.addItem ("All formats", 1);
    formatFilter.addItem ("SFZ", 2);
    formatFilter.addItem ("SF2", 3);
    formatFilter.setSelectedId (1, juce::dontSendNotification);
    formatFilter.onChange = [this] { applyFilter(); };
    moreButton.setTooltip ("Automatic categories and library tools");
    moreButton.onClick = [this] { showMoreMenu(); };
    makePrimary (loadButton);
    loadButton.onClick = [this] { loadRow (table.getSelectedRow(), false); };
    loadNewButton.onClick = [this] { loadRow (table.getSelectedRow(), true); };

    categoryModel = std::make_unique<CategoryModel> (*this);
    categoryList.setModel (categoryModel.get());
    categoryList.setRowHeight (30);
    categoryList.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);

    tableModel = std::make_unique<TableModel> (*this);
    table.setModel (tableModel.get());
    table.setRowHeight (26);
    table.setMultipleSelectionEnabled (true);
    table.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
    auto& header = table.getHeader();
    header.setColour (juce::TableHeaderComponent::backgroundColourId, colours::unit);
    header.setColour (juce::TableHeaderComponent::textColourId, colours::dim);
    header.setColour (juce::TableHeaderComponent::outlineColourId, juce::Colours::black);
    header.setColour (juce::TableHeaderComponent::highlightColourId, colours::unitHi);
    const int columnFlags = juce::TableHeaderComponent::defaultFlags;
    header.addColumn ("Name", colName, 230, 80, -1, columnFlags);
    header.addColumn ("Category", colCategory, 140, 70, -1, columnFlags);
    header.addColumn ("Format", colFormat, 60, 50, -1, columnFlags);
    header.addColumn ("Preset", colPreset, 64, 50, -1, columnFlags);
    header.addColumn ("Library folder", colFolder, 150, 60, -1, columnFlags);
    header.addColumn ("File", colFile, 180, 60, -1, columnFlags);
    header.addColumn ("Size", colSize, 70, 50, -1, columnFlags);
    header.addColumn ("Added", colAdded, 86, 60, -1, columnFlags);
    header.setStretchToFitActive (true);
    header.setSortColumnId (colName, true);

    for (auto* comp : std::initializer_list<juce::Component*> { &search, &formatFilter, &moreButton, &categoryList, &table, &loadButton, &loadNewButton })
        addChildComponent (comp);

    // ---- Import page
    sourceModel = std::make_unique<SourceModel> (*this);
    sourceList.setModel (sourceModel.get());
    sourceList.setRowHeight (38);
    sourceList.setMultipleSelectionEnabled (true);
    sourceList.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
    addFolders.setTooltip ("Choose one or more folders; every .sfz and .sf2 inside is imported");
    addFolders.onClick = [this] { chooseSources (true); };
    addFiles.onClick = [this] { chooseSources (false); };
    removeSource.onClick = [this] { removeSelectedSources(); };
    clearSources.onClick = [this]
    {
        sources.clear();
        sourceList.updateContent();
        updateImportControls();
        repaint();
    };
    makePrimary (startButton);
    startButton.onClick = [this] { startImport(); };
    stopButton.setTooltip ("Stop after the current file. Instruments added so far stay in the library.");
    stopButton.onClick = [this] { if (job >= 0) lib.cancelJob (job); };
    showImported.onClick = [this] { selectCategory (-1); setPage (browsePage); };

    auto& settings = ctx.services().settings();
    layoutChoice.box.addItem ("A folder per category", 1);
    layoutChoice.box.addItem ("Folders as on disk", 2);
    layoutChoice.box.addItem ("One folder", 3);
    layoutChoice.box.setSelectedId (juce::jlimit (1, 3, settings.getIntValue ("bulkImportLayout", 1)), juce::dontSendNotification);
    layoutChoice.box.setTooltip ("Library folders for the imported instruments. Every instrument gets a category either way.");
    baseChoice.box.setEditableText (true);
    baseChoice.box.setTooltip ("Library folder to import into; type a new name to create it");
    sfzToggle.setToggleState (settings.getBoolValue ("bulkImportSfz", true), juce::dontSendNotification);
    sf2Toggle.setToggleState (settings.getBoolValue ("bulkImportSf2", true), juce::dontSendNotification);
    recursiveToggle.setToggleState (settings.getBoolValue ("bulkImportRecursive", true), juce::dontSendNotification);
    skipToggle.setToggleState (settings.getBoolValue ("bulkImportSkipExisting", true), juce::dontSendNotification);

    for (auto* comp : std::initializer_list<juce::Component*> { &sourceList, &addFolders, &addFiles, &removeSource, &clearSources, &startButton,
                                                                &stopButton, &showImported, &layoutChoice, &baseChoice, &sfzToggle, &sf2Toggle,
                                                                &recursiveToggle, &skipToggle })
        addChildComponent (comp);

    lib.addChangeListener (this);
    refresh();
    refreshBaseFolders();
    categoryList.selectRow (0);
    job = lib.lastBulkJob();
    if (job >= 0)
    {
        jobState = lib.jobInfo (job);
        if (! jobState.finished) startTimerHz (10);
    }
    updateImportControls();
    setPage (startPage);
}

LibraryBrowserDialog::~LibraryBrowserDialog()
{
    stopTimer();
    lib.removeChangeListener (this);
    categoryList.setModel (nullptr);
    table.setModel (nullptr);
    sourceList.setModel (nullptr);
}

void LibraryBrowserDialog::setPage (int p)
{
    page = p == importPage ? importPage : browsePage;
    for (int i = 0; i < 2; ++i) pageButtons[i].setToggleState (i == page, juce::dontSendNotification);
    const bool browse = page == browsePage;
    for (auto* comp : std::initializer_list<juce::Component*> { &search, &formatFilter, &moreButton, &categoryList, &table, &loadButton, &loadNewButton })
        comp->setVisible (browse);
    for (auto* comp : std::initializer_list<juce::Component*> { &sourceList, &addFolders, &addFiles, &removeSource, &clearSources, &startButton,
                                                                &stopButton, &showImported, &layoutChoice, &baseChoice, &sfzToggle, &sf2Toggle,
                                                                &recursiveToggle, &skipToggle })
        comp->setVisible (! browse);
    if (browse) refresh();
    resized();
    repaint();
}

void LibraryBrowserDialog::layout (juce::Rectangle<int> r)
{
    auto top = r.removeFromTop (30);
    for (auto& b : pageButtons) { b.setBounds (top.removeFromLeft (120)); top.removeFromLeft (4); }
    top.removeFromLeft (20);
    moreButton.setBounds (top.removeFromRight (36));
    top.removeFromRight (8);
    formatFilter.setBounds (top.removeFromRight (124));
    top.removeFromRight (8);
    search.setBounds (top);
    r.removeFromTop (12);

    {   // Browse page
        auto b = r;
        auto bottom = b.removeFromBottom (32);
        loadButton.setBounds (bottom.removeFromRight (190));
        bottom.removeFromRight (8);
        loadNewButton.setBounds (bottom.removeFromRight (170));
        statusArea = bottom.withTrimmedRight (12);
        b.removeFromBottom (10);
        detailsArea = b.removeFromBottom (juce::jlimit (64, 104, b.getHeight() / 4));
        b.removeFromBottom (10);
        auto left = b.removeFromLeft (juce::jlimit (190, 250, b.getWidth() / 4));
        categoryHeader = left.removeFromTop (24);
        categoryList.setBounds (left.reduced (1));
        // The whole list of categories fits without scrolling down to a 22 px row
        categoryList.setRowHeight (juce::jlimit (22, 30, (categoryList.getHeight() - 4) / (kNumCategories + 1)));
        b.removeFromLeft (12);
        table.setBounds (b.reduced (1));
    }
    {   // Import page
        auto b = r;
        auto bottom = b.removeFromBottom (32);
        startButton.setBounds (bottom.removeFromRight (170));
        bottom.removeFromRight (8);
        stopButton.setBounds (bottom.removeFromRight (90));
        bottom.removeFromRight (8);
        showImported.setBounds (bottom.removeFromRight (170));
        b.removeFromBottom (10);
        progressArea = b.removeFromBottom (60);
        b.removeFromBottom (12);
        auto right = b.removeFromRight (juce::jlimit (280, 340, b.getWidth() / 3));
        b.removeFromRight (18);
        sourcesHeader = b.removeFromTop (24);
        auto buttons = b.removeFromBottom (30);
        addFolders.setBounds (buttons.removeFromLeft (130));
        buttons.removeFromLeft (6);
        addFiles.setBounds (buttons.removeFromLeft (120));
        clearSources.setBounds (buttons.removeFromRight (80));
        buttons.removeFromRight (6);
        removeSource.setBounds (buttons.removeFromRight (90));
        b.removeFromBottom (8);
        sourceList.setBounds (b.reduced (1));
        optionsHeader = right.removeFromTop (24);
        layoutChoice.setBounds (right.removeFromTop (42));
        right.removeFromTop (6);
        baseChoice.setBounds (right.removeFromTop (42));
        right.removeFromTop (10);
        for (auto* t : { &sfzToggle, &sf2Toggle, &recursiveToggle, &skipToggle }) t->setBounds (right.removeFromTop (24));
        right.removeFromTop (14);
        chartArea = right;
    }
}

void LibraryBrowserDialog::paint (juce::Graphics& g)
{
    Overlay::paint (g);
    if (page == browsePage)
    {
        g.setColour (colours::dim);
        g.setFont (Fonts::semibold (12.5f));
        g.drawText ("Categories", categoryHeader, juce::Justification::centredLeft);
        drawWell (g, categoryList.getBounds().expanded (1).toFloat());
        drawWell (g, table.getBounds().expanded (1).toFloat());
        if (all.empty())
        {
            g.setColour (colours::dim);
            g.setFont (Fonts::body (14.0f));
            g.drawFittedText ("The library is empty.\nUse Bulk import, or drop folders with .sfz and .sf2 files here.",
                              table.getBounds().withTrimmedTop (table.getHeaderHeight()).reduced (30), juce::Justification::centred, 3);
        }
        paintDetails (g, detailsArea);

        juce::String s = juce::String ((int) rows.size()) + " of " + juce::String ((int) all.size()) + " instruments";
        if (category >= 0) s << " in " << categoryName (categoryAt (category));
        if (job >= 0 && ! jobState.finished)
            s << "    Importing: " << jobState.filesScanned << " / " << jobState.filesTotal << " files, " << jobState.added << " added";
        g.setFont (Fonts::body (12.0f));
        g.setColour (colours::faint);
        g.drawText (s, statusArea, juce::Justification::centredLeft, true);
    }
    else paintImport (g);

    if (dragOver)
    {
        auto p = panelBounds().toFloat().reduced (6.0f);
        g.setColour (colours::amber.withAlpha (0.07f));
        g.fillRoundedRectangle (p, 8.0f);
        juce::Path outline, dashed;
        outline.addRoundedRectangle (p, 8.0f);
        const float dashes[] = { 8.0f, 6.0f };
        juce::PathStrokeType (2.0f).createDashedStroke (dashed, outline, dashes, 2);
        g.setColour (colours::amber);
        g.fillPath (dashed);
    }
}

void LibraryBrowserDialog::paintDetails (juce::Graphics& g, juce::Rectangle<int> area) const
{
    drawWell (g, area.toFloat());
    auto r = area.reduced (14, 10);
    const auto sel = selectedInstruments();
    if (sel.empty())
    {
        g.setColour (colours::faint);
        g.setFont (Fonts::body (12.5f));
        g.drawFittedText ("Select an instrument to see its details. Double-click or press Enter to load it into the selected channel; "
                          "right-click to change its category, add it to favourites or remove it.", r, juce::Justification::centredLeft, 3);
        return;
    }
    if (sel.size() > 1)
    {
        CategoryCounts c {};
        for (auto& in : sel) ++c[(size_t) in.category];
        juce::StringArray parts;
        for (int i = 0; i < kNumCategories; ++i)
            if (c[(size_t) i] > 0) parts.add (categoryName (categoryAt (i)) + " " + juce::String (c[(size_t) i]));
        g.setColour (colours::text);
        g.setFont (Fonts::semibold (14.0f));
        g.drawText (juce::String ((int) sel.size()) + " instruments selected", r.removeFromTop (22), juce::Justification::centredLeft, true);
        g.setColour (colours::dim);
        g.setFont (Fonts::body (12.5f));
        g.drawFittedText (parts.joinIntoString (",  ") + "\nRight-click to set their category, add them to favourites or remove them from the library.",
                          r, juce::Justification::topLeft, 3);
        return;
    }

    const auto& in = sel.front();
    const bool exists = in.file.existsAsFile();
    auto line = r.removeFromTop (22);
    const auto nameFont = Fonts::semibold (15.0f);
    g.setFont (nameFont);
    g.setColour (exists ? colours::text : colours::red);
    const int nameW = juce::jmin (line.getWidth() / 2, juce::GlyphArrangement::getStringWidthInt (nameFont, in.name) + 4);
    g.drawText (in.name, line.removeFromLeft (nameW), juce::Justification::centredLeft, true);
    line.removeFromLeft (12);
    const auto chip = categoryName (in.category);
    const auto chipFont = Fonts::semibold (11.5f);
    const int chipW = juce::GlyphArrangement::getStringWidthInt (chipFont, chip) + 28;
    const auto chipR = line.removeFromLeft (chipW).withSizeKeepingCentre (chipW, 20).toFloat();
    const auto cc = categoryColour (in.category);
    g.setColour (cc.withAlpha (0.16f));
    g.fillRoundedRectangle (chipR, 10.0f);
    g.setColour (cc.withAlpha (0.7f));
    g.drawRoundedRectangle (chipR.reduced (0.5f), 10.0f, 1.0f);
    drawDot (g, cc, chipR.getX() + 11.0f, chipR.getCentreY(), 3.5f);
    g.setColour (cc.brighter (0.25f));
    g.setFont (chipFont);
    g.drawText (chip, chipR.withTrimmedLeft (19.0f), juce::Justification::centredLeft);
    line.removeFromLeft (10);
    g.setFont (Fonts::body (11.5f));
    g.setColour (colours::faint);
    g.drawText (in.categoryManual ? juce::String ("set by hand") : "automatic: " + in.categoryReason, line, juce::Justification::centredLeft, true);
    r.removeFromTop (6);

    auto row = [&g] (juce::Rectangle<int>& col, const juce::String& label, const juce::String& value, juce::Colour colour)
    {
        if (col.getHeight() < 16) return;
        auto l = col.removeFromTop (19);
        g.setFont (Fonts::body (11.5f));
        g.setColour (colours::faint);
        g.drawText (label, l.removeFromLeft (96), juce::Justification::centredLeft);
        g.setFont (Fonts::body (12.5f));
        g.setColour (colour);
        g.drawText (value, l, juce::Justification::centredLeft, true);
    };
    auto left = r.removeFromLeft (r.getWidth() * 3 / 5);
    auto right = r.withTrimmedLeft (18);
    row (left, "File", exists ? in.file.getFullPathName() : in.file.getFullPathName() + "  (missing)", exists ? colours::text : colours::red);
    row (left, "Library folder", in.directory, colours::text);
    row (left, "Description", in.description.isNotEmpty() ? in.description : juce::String ("-"), colours::dim);
    juce::String format = in.formatFamily + " " + in.formatVersion;
    if (in.bank >= 0) format << "   bank " << in.bank << ", program " << in.program;
    row (right, "Format", format, colours::text);
    row (right, "File size", sizeText (in.size) + (in.index > 0 ? "   instrument " + juce::String (in.index) + " in the file" : juce::String()), colours::text);
    row (right, "Product", in.product.isNotEmpty() ? in.product + (in.artists.isNotEmpty() ? " / " + in.artists : juce::String()) : juce::String ("-"), colours::dim);
}

void LibraryBrowserDialog::paintImport (juce::Graphics& g) const
{
    g.setColour (colours::dim);
    g.setFont (Fonts::semibold (12.5f));
    g.drawText ("Folders and files to import", sourcesHeader, juce::Justification::centredLeft);
    g.drawText ("Options", optionsHeader, juce::Justification::centredLeft);

    drawWell (g, sourceList.getBounds().expanded (1).toFloat());
    if (sources.isEmpty())
    {
        g.setColour (colours::dim);
        g.setFont (Fonts::body (14.0f));
        g.drawFittedText ("Drop folders or .sfz / .sf2 files here,\nor use Add folders and Add files below.",
                          sourceList.getBounds().reduced (20), juce::Justification::centred, 3);
    }

    // Progress
    drawWell (g, progressArea.toFloat());
    auto r = progressArea.reduced (14, 10);
    if (job < 0)
    {
        g.setColour (colours::faint);
        g.setFont (Fonts::body (12.0f));
        g.drawFittedText ("Each instrument is sorted into a category by its name, its General MIDI program (SoundFont presets) or its folder names. "
                          "Files stay where they are: the library only points to them. Fix a category later with a right-click in Browse.",
                          r, juce::Justification::centredLeft, 3);
    }
    else
    {
        const auto& s = jobState;
        auto bar = r.removeFromTop (8).toFloat();
        g.setColour (juce::Colour (0xff14181b));
        g.fillRoundedRectangle (bar, 4.0f);
        if (s.collecting && ! s.finished)
        {
            const double t = juce::Time::getMillisecondCounterHiRes() * 0.001;
            const float w = bar.getWidth() * 0.2f;
            const float x = bar.getX() + (float) std::fmod (t * 0.6, 1.0) * (bar.getWidth() - w);
            g.setColour (colours::amber.withAlpha (0.7f));
            g.fillRoundedRectangle (x, bar.getY(), w, bar.getHeight(), 4.0f);
        }
        else
        {
            g.setColour (s.finished ? (s.cancelled ? colours::amberDim : colours::teal) : colours::amber);
            g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * (float) s.status / 100.0f), 4.0f);
        }
        r.removeFromTop (6);
        juce::String text;
        if (s.collecting && ! s.finished) text << "Looking for instruments... " << s.filesTotal << " files found";
        else
        {
            text << (s.finished ? (s.cancelled ? "Stopped.  " : "Done.  ") : "Reading  ")
                 << s.filesScanned << " / " << s.filesTotal << " files    " << s.added << " instruments added";
            if (s.skipped > 0) text << "    " << s.skipped << " already in the library";
            if (s.failed > 0) text << "    " << s.failed << " files could not be read";
        }
        g.setColour (colours::text);
        g.setFont (Fonts::body (12.5f));
        g.drawText (text, r.removeFromTop (18), juce::Justification::centredLeft, true);
        g.setColour (colours::faint);
        g.setFont (Fonts::body (11.0f));
        g.drawText (s.scanning, r, juce::Justification::centredLeft, true);
    }

    // Instruments added per category
    auto c = chartArea;
    g.setColour (colours::dim);
    g.setFont (Fonts::semibold (12.5f));
    g.drawText (job >= 0 ? "Added per category" : "Categories", c.removeFromTop (20), juce::Justification::centredLeft);
    c.removeFromTop (4);
    const int rowH = juce::jlimit (10, 17, c.getHeight() / kNumCategories);
    int maxN = 1;
    for (auto n : jobState.categories) maxN = juce::jmax (maxN, n);
    for (int i = 0; i < kNumCategories; ++i)
    {
        auto line = c.removeFromTop (rowH);
        if (line.getHeight() < 9) break;
        const auto cat = categoryAt (i);
        const int n = job >= 0 ? jobState.categories[(size_t) i] : 0;
        drawDot (g, categoryColour (cat).withMultipliedAlpha (n > 0 || job < 0 ? 1.0f : 0.4f), (float) line.getX() + 4.0f, (float) line.getCentreY(), 3.0f);
        g.setFont (Fonts::body (11.0f));
        g.setColour (n > 0 ? colours::text : colours::faint);
        g.drawText (categoryName (cat), line.withTrimmedLeft (13).removeFromLeft (112), juce::Justification::centredLeft, true);
        g.setColour (n > 0 ? colours::dim : colours::faint);
        g.drawText (juce::String (n), line.removeFromRight (36), juce::Justification::centredRight);
        auto barArea = line.withTrimmedLeft (128).withTrimmedRight (6).toFloat();
        barArea = barArea.withSizeKeepingCentre (barArea.getWidth(), (float) rowH * 0.45f);
        g.setColour (juce::Colour (0xff14181b));
        g.fillRoundedRectangle (barArea, 2.0f);
        if (n > 0)
        {
            g.setColour (categoryColour (cat).withAlpha (0.85f));
            g.fillRoundedRectangle (barArea.withWidth (juce::jmax (3.0f, barArea.getWidth() * (float) n / (float) maxN)), 2.0f);
        }
    }
}

bool LibraryBrowserDialog::keyPressed (const juce::KeyPress& k)
{
    if (k.getModifiers().isCommandDown() && k.getKeyCode() == 'F')
    {
        setPage (browsePage);
        search.grabKeyboardFocus();
        return true;
    }
    return Overlay::keyPressed (k);
}

// ---- Browse page

void LibraryBrowserDialog::refresh()
{
    all = lib.listInstruments ("/", true);
    applyFilter();
}

void LibraryBrowserDialog::applyFilter()
{
    std::set<int> keep;
    for (auto& in : selectedInstruments()) keep.insert (in.id);

    juce::StringArray words;
    words.addTokens (search.getText(), " ", "\"");
    words.trim();
    words.removeEmptyStrings();
    const int fmt = formatFilter.getSelectedId();
    rows.clear();
    counts = {};
    totalShown = 0;
    for (auto& in : all)
    {
        if (fmt == 2 && ! in.formatFamily.equalsIgnoreCase ("SFZ")) continue;
        if (fmt == 3 && ! in.formatFamily.equalsIgnoreCase ("SF2")) continue;
        if (! words.isEmpty())
        {
            const auto hay = in.name + " " + in.directory + " " + in.file.getFileName() + " " + in.product + " " + in.keywords + " "
                             + categoryName (in.category) + " " + in.description;
            bool match = true;
            for (auto& w : words) if (! hay.containsIgnoreCase (w)) { match = false; break; }
            if (! match) continue;
        }
        ++counts[(size_t) in.category];
        ++totalShown;
        if (category >= 0 && (int) in.category != category) continue;
        rows.push_back (in);
    }
    maxCount = *std::max_element (counts.begin(), counts.end());

    const int col = sortColumn;
    const bool forwards = sortForwards;
    std::sort (rows.begin(), rows.end(), [col, forwards] (const LibraryInstrument& a, const LibraryInstrument& b)
    {
        int c = 0;
        switch (col)
        {
            case colCategory: c = (int) a.category - (int) b.category; break;
            case colFormat:   c = a.formatFamily.compareIgnoreCase (b.formatFamily); break;
            case colPreset:   c = (a.bank * 128 + a.program) - (b.bank * 128 + b.program); break;
            case colFolder:   c = a.directory.compareNatural (b.directory); break;
            case colFile:     c = a.file.getFullPathName().compareNatural (b.file.getFullPathName()); break;
            case colSize:     c = a.size < b.size ? -1 : (a.size > b.size ? 1 : 0); break;
            case colAdded:    c = a.created < b.created ? -1 : (a.created > b.created ? 1 : 0); break;
            default: break;
        }
        if (c == 0) c = a.name.compareNatural (b.name);
        if (c == 0) c = a.id - b.id;
        return forwards ? c < 0 : c > 0;
    });

    table.updateContent();
    juce::SparseSet<int> sel;
    for (int i = 0; i < (int) rows.size(); ++i)
        if (keep.count (rows[(size_t) i].id) > 0) sel.addRange ({ i, i + 1 });
    table.setSelectedRows (sel, juce::dontSendNotification);
    table.repaint();
    categoryList.repaint();
    selectionChanged();
    repaint (statusArea);
}

void LibraryBrowserDialog::setCategoryFilter (int c)
{
    category = juce::isPositiveAndBelow (c, kNumCategories) ? c : -1;
    applyFilter();
    repaint (statusArea);
}

void LibraryBrowserDialog::selectCategory (int c)
{
    categoryList.selectRow (juce::isPositiveAndBelow (c, kNumCategories) ? c + 1 : 0);
}

void LibraryBrowserDialog::selectRow (int row)
{
    if (juce::isPositiveAndBelow (row, (int) rows.size())) table.selectRow (row);
}

void LibraryBrowserDialog::selectionChanged()
{
    const auto sel = selectedInstruments();
    const bool one = sel.size() == 1 && sel.front().file.existsAsFile();
    const int ch = ctx.selectedChannel();
    loadButton.setButtonText (ctx.sampler().isChannel (ch) ? "Load into channel " + channelLabel (ch) : juce::String ("Load into a new channel"));
    loadButton.setEnabled (one);
    loadNewButton.setEnabled (one);
    repaint (detailsArea);
}

std::vector<LibraryInstrument> LibraryBrowserDialog::selectedInstruments() const
{
    std::vector<LibraryInstrument> out;
    const auto set = table.getSelectedRows();
    for (int i = 0; i < set.size(); ++i)
    {
        const int r = set[i];
        if (juce::isPositiveAndBelow (r, (int) rows.size())) out.push_back (rows[(size_t) r]);
    }
    return out;
}

void LibraryBrowserDialog::loadRow (int row, bool newChannel)
{
    if (! juce::isPositiveAndBelow (row, (int) rows.size())) return;
    const auto in = rows[(size_t) row];
    if (! in.file.existsAsFile()) { ctx.setStatus ("The file of " + in.name + " is missing: " + in.file.getFullPathName()); return; }
    ctx.loadIntoChannel (newChannel ? -1 : ctx.selectedChannel(), in.file, in.index);
    selectionChanged();
}

void LibraryBrowserDialog::setSelectedCategory (Category c)
{
    const auto sel = selectedInstruments();
    for (auto& in : sel) lib.setInstrumentCategory (in.id, c);
    lib.save();
    ctx.setStatus (juce::String ((int) sel.size()) + " instrument(s) moved to " + categoryName (c));
}

void LibraryBrowserDialog::removeSelected()
{
    const auto sel = selectedInstruments();
    if (sel.empty()) return;
    for (auto& in : sel) lib.removeInstrument (in.id);
    lib.save();
    ctx.setStatus (juce::String ((int) sel.size()) + " instrument(s) removed from the library (files kept)");
}

void LibraryBrowserDialog::showRowMenu (int row)
{
    if (! table.isRowSelected (row)) table.selectRow (row);
    const auto sel = selectedInstruments();
    if (sel.empty()) return;
    const bool single = sel.size() == 1;
    const auto first = sel.front();
    const bool exists = first.file.existsAsFile();
    const int ch = ctx.selectedChannel();

    juce::PopupMenu m;
    if (ctx.sampler().isChannel (ch))
        m.addItem ("Load into channel " + channelLabel (ch), single && exists, false, [this, row] { loadRow (row, false); });
    m.addItem ("Load into a new channel", single && exists, false, [this, row] { loadRow (row, true); });
    m.addSeparator();

    juce::PopupMenu cats;
    for (int i = 0; i < kNumCategories; ++i)
    {
        const auto c = categoryAt (i);
        const bool ticked = std::all_of (sel.begin(), sel.end(), [c] (const LibraryInstrument& in) { return in.category == c; });
        cats.addItem (categoryName (c), true, ticked, [this, c] { setSelectedCategory (c); });
    }
    m.addSubMenu (single ? "Set category" : "Set category of " + juce::String ((int) sel.size()) + " instruments", cats);
    const bool anyManual = std::any_of (sel.begin(), sel.end(), [] (const LibraryInstrument& in) { return in.categoryManual; });
    m.addItem ("Use the automatic category", anyManual, false, [this, sel]
    {
        for (auto& in : sel) lib.resetInstrumentCategory (in.id);
        lib.save();
    });

    juce::PopupMenu favs;
    auto& f = ctx.services().favourites();
    for (int i = 0; i < (int) f.lists().size(); ++i)
        favs.addItem (f.lists()[(size_t) i].name, [this, i, sel]
        {
            auto& fv = ctx.services().favourites();
            for (auto& in : sel) fv.addItem (i, { in.name, in.file, in.index });
            fv.save();
            ctx.setStatus ("Added " + juce::String ((int) sel.size()) + " instrument(s) to " + fv.lists()[(size_t) i].name);
        });
    favs.addSeparator();
    favs.addItem ("New list", [this, sel]
    {
        auto& fv = ctx.services().favourites();
        const int i = fv.addList ("Favourites");
        for (auto& in : sel) fv.addItem (i, { in.name, in.file, in.index });
        fv.save();
    });
    m.addSubMenu ("Add to favourites", favs);
    m.addSeparator();
    m.addItem ("Show in file browser", single && exists, false, [file = first.file] { file.revealToUser(); });
    m.addItem (single ? juce::String ("Remove from library (Del)") : "Remove " + juce::String ((int) sel.size()) + " instruments from library (Del)",
               [this] { removeSelected(); });
    m.showMenuAsync (juce::PopupMenu::Options().withMousePosition());
}

void LibraryBrowserDialog::showMoreMenu()
{
    juce::PopupMenu m;
    m.addItem ("Categorise again (keeps categories set by hand)", [this]
    {
        const int n = lib.reclassifyAll (false);
        lib.save();
        ctx.setStatus (juce::String (n) + " instrument(s) moved to another category");
    });
    m.addItem ("Categorise every instrument again", [this]
    {
        const int n = lib.reclassifyAll (true);
        lib.save();
        ctx.setStatus (juce::String (n) + " instrument(s) moved to another category");
    });
    m.addSeparator();
    m.addItem ("Bulk import...", [this] { setPage (importPage); });
    m.addItem ("Show library file", [this] { lib.getStorageFile().revealToUser(); });
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&moreButton));
}

void LibraryBrowserDialog::textEditorTextChanged (juce::TextEditor&) { applyFilter(); }

void LibraryBrowserDialog::changeListenerCallback (juce::ChangeBroadcaster*)
{
    refresh();
    refreshBaseFolders();
}

// ---- Import page

void LibraryBrowserDialog::chooseSources (bool folders)
{
    auto& settings = ctx.services().settings();
    const auto start = settings.getValue ("lastImportFolder", juce::File::getSpecialLocation (juce::File::userHomeDirectory).getFullPathName());
    chooser = std::make_unique<juce::FileChooser> (folders ? "Choose folders with instruments" : "Choose .sfz and .sf2 files",
                                                   juce::File (start), folders ? juce::String() : juce::String ("*.sfz;*.sf2"));
    const int chooserFlags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectMultipleItems
                             | (folders ? juce::FileBrowserComponent::canSelectDirectories : juce::FileBrowserComponent::canSelectFiles);
    chooser->launchAsync (chooserFlags, [this] (const juce::FileChooser& fc)
    {
        const auto results = fc.getResults();
        if (results.isEmpty()) return;
        ctx.services().settings().setValue ("lastImportFolder", results[0].getParentDirectory().getFullPathName());
        addSources (results);
    });
}

void LibraryBrowserDialog::addSources (const juce::Array<juce::File>& files)
{
    for (auto& f : files)
        if (isImportable (f) && ! sources.contains (f)) sources.add (f);
    sourceList.updateContent();
    sourceList.repaint();
    updateImportControls();
    repaint();
}

void LibraryBrowserDialog::removeSelectedSources()
{
    const auto sel = sourceList.getSelectedRows();
    for (int i = sel.size(); --i >= 0;) sources.remove (sel[i]);
    sourceList.deselectAllRows();
    sourceList.updateContent();
    updateImportControls();
    repaint();
}

void LibraryBrowserDialog::refreshBaseFolders()
{
    auto current = baseChoice.box.getText().trim();
    if (current.isEmpty()) current = "/";
    baseChoice.box.clear (juce::dontSendNotification);
    baseChoice.box.addItem ("/", 1);
    int id = 2;
    for (auto& d : lib.listDirectories ("/", false)) baseChoice.box.addItem (d, id++);
    baseChoice.box.setText (current, juce::dontSendNotification);
}

void LibraryBrowserDialog::startImport()
{
    if (sources.isEmpty()) { ctx.setStatus ("Add folders or files to import first"); return; }
    if (job >= 0 && ! lib.jobInfo (job).finished) return;
    BulkImportOptions o;
    const int layoutId = layoutChoice.box.getSelectedId();
    o.layout = layoutId == 2 ? BulkImportOptions::Layout::keepFolders
             : layoutId == 3 ? BulkImportOptions::Layout::singleFolder : BulkImportOptions::Layout::byCategory;
    o.baseDir = baseChoice.box.getText().trim().isEmpty() ? juce::String ("/") : baseChoice.box.getText().trim();
    o.recursive = recursiveToggle.getToggleState();
    o.skipExisting = skipToggle.getToggleState();
    o.sfz = sfzToggle.getToggleState();
    o.sf2 = sf2Toggle.getToggleState();
    if (! o.sfz && ! o.sf2) { ctx.setStatus ("Choose at least one file type to import"); return; }

    auto& settings = ctx.services().settings();
    settings.setValue ("bulkImportLayout", juce::jmax (1, layoutId));
    settings.setValue ("bulkImportSfz", o.sfz);
    settings.setValue ("bulkImportSf2", o.sf2);
    settings.setValue ("bulkImportRecursive", o.recursive);
    settings.setValue ("bulkImportSkipExisting", o.skipExisting);

    job = lib.bulkImport (sources, o, true);
    jobState = lib.jobInfo (job);
    ticks = 0;
    startTimerHz (10);
    ctx.setStatus ("Importing " + juce::String (sources.size()) + (sources.size() == 1 ? " source" : " sources") + " into the library...");
    updateImportControls();
    repaint();
}

void LibraryBrowserDialog::updateImportControls()
{
    const bool running = job >= 0 && ! jobState.finished;
    startButton.setEnabled (! running && ! sources.isEmpty());
    stopButton.setEnabled (running);
    showImported.setEnabled (! running);
    removeSource.setEnabled (! running && sourceList.getNumSelectedRows() > 0);
    clearSources.setEnabled (! running && ! sources.isEmpty());
    for (auto* comp : std::initializer_list<juce::Component*> { &addFolders, &addFiles, &layoutChoice, &baseChoice, &sfzToggle, &sf2Toggle,
                                                                &recursiveToggle, &skipToggle })
        comp->setEnabled (! running);
}

void LibraryBrowserDialog::timerCallback()
{
    if (job < 0) { stopTimer(); return; }
    jobState = lib.jobInfo (job);
    if (jobState.finished)
    {
        stopTimer();
        int used = 0;
        for (auto n : jobState.categories) if (n > 0) ++used;
        juce::String s = (jobState.cancelled ? "Import stopped: " : "Import finished: ") + juce::String (jobState.added) + " instrument(s) in "
                         + juce::String (used) + (used == 1 ? " category" : " categories");
        if (jobState.skipped > 0) s << ", " << jobState.skipped << " already in the library";
        if (jobState.failed > 0) s << ", " << jobState.failed << " file(s) could not be read";
        ctx.setStatus (s);
        refresh();
        refreshBaseFolders();
    }
    else if (page == browsePage && ++ticks % 10 == 0) refresh();
    updateImportControls();
    repaint();
}

// ---- File drops

bool LibraryBrowserDialog::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& p : files) if (isImportable (juce::File (p))) return true;
    return false;
}

void LibraryBrowserDialog::fileDragEnter (const juce::StringArray&, int, int) { dragOver = true; repaint(); }
void LibraryBrowserDialog::fileDragExit (const juce::StringArray&) { dragOver = false; repaint(); }

void LibraryBrowserDialog::filesDropped (const juce::StringArray& files, int, int)
{
    dragOver = false;
    juce::Array<juce::File> list;
    for (auto& p : files) list.add (juce::File (p));
    setPage (importPage);
    addSources (list);
}

} // namespace linus::ui
