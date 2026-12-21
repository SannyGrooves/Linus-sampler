#pragma once

#include "ui/Dialogs.h"

namespace linus::ui
{

/** Colour of a category's dot, bar and chip. */
juce::Colour categoryColour (Category c);

/** Detailed library browser (F-21): one list of every category with counts, a sortable instrument table with
    a details pane, and bulk import of many .sfz / .sf2 files that sorts each instrument into a category.
    Folders and instrument files can be dropped on it from the file manager. */
class LibraryBrowserDialog final : public Overlay,
                                   public juce::FileDragAndDropTarget,
                                   private juce::ChangeListener,
                                   private juce::Timer,
                                   private juce::TextEditor::Listener
{
public:
    enum Page { browsePage = 0, importPage = 1 };

    /** `library` is the shared library unless a test passes its own. */
    LibraryBrowserDialog (UiContext& c, int page = browsePage, InstrumentLibrary* library = nullptr);
    ~LibraryBrowserDialog() override;

    void paint (juce::Graphics&) override;
    bool keyPressed (const juce::KeyPress&) override;

    void setPage (int p);
    /** Shows one category (-1: all instruments). */
    void selectCategory (int category);
    void selectRow (int row);
    int numRows() const { return (int) rows.size(); }
    /** Adds folders / instrument files to the import list (duplicates and other files are ignored). */
    void addSources (const juce::Array<juce::File>& files);

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragEnter (const juce::StringArray&, int, int) override;
    void fileDragExit (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray& files, int, int) override;

private:
    struct CategoryModel;
    struct TableModel;
    struct SourceModel;
    enum Column { colName = 1, colCategory, colFormat, colPreset, colFolder, colFile, colSize, colAdded };

    void layout (juce::Rectangle<int> content) override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;
    void textEditorTextChanged (juce::TextEditor&) override;

    // Browse page
    void refresh();
    void applyFilter();
    void setCategoryFilter (int category);
    void selectionChanged();
    std::vector<LibraryInstrument> selectedInstruments() const;
    void loadRow (int row, bool newChannel);
    void showRowMenu (int row);
    void showMoreMenu();
    void removeSelected();
    void setSelectedCategory (Category c);
    void paintDetails (juce::Graphics&, juce::Rectangle<int>) const;

    // Import page
    void chooseSources (bool folders);
    void removeSelectedSources();
    void startImport();
    void refreshBaseFolders();
    void updateImportControls();
    void paintImport (juce::Graphics&) const;

    UiContext& ctx;
    InstrumentLibrary& lib;
    int page = browsePage;
    juce::TextButton pageButtons[2];

    // Browse page
    juce::TextEditor search;
    juce::ComboBox formatFilter;
    juce::TextButton moreButton { "..." }, loadButton { "Load" }, loadNewButton { "Load into new channel" };
    std::unique_ptr<CategoryModel> categoryModel;
    std::unique_ptr<TableModel> tableModel;
    juce::ListBox categoryList;
    juce::TableListBox table;
    std::vector<LibraryInstrument> all, rows;
    CategoryCounts counts {};
    int totalShown = 0, maxCount = 0, category = -1;
    int sortColumn = colName;
    bool sortForwards = true;
    juce::Rectangle<int> categoryHeader, detailsArea, statusArea;

    // Import page
    std::unique_ptr<SourceModel> sourceModel;
    juce::ListBox sourceList;
    juce::Array<juce::File> sources;
    juce::TextButton addFolders { "Add folders..." }, addFiles { "Add files..." }, removeSource { "Remove" }, clearSources { "Clear" };
    juce::TextButton startButton { "Import" }, stopButton { "Stop" }, showImported { "Browse the library" };
    ChoiceControl layoutChoice { "Put instruments in" }, baseChoice { "Inside library folder" };
    juce::ToggleButton sfzToggle { "SFZ files (.sfz)" }, sf2Toggle { "SoundFonts (.sf2)" },
                       recursiveToggle { "Include sub folders" }, skipToggle { "Skip instruments already in the library" };
    juce::Rectangle<int> sourcesHeader, optionsHeader, progressArea, chartArea;
    int job = -1, ticks = 0;
    ScanJobInfo jobState;

    bool dragOver = false;
    std::unique_ptr<juce::FileChooser> chooser;
};

} // namespace linus::ui
