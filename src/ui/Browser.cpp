#include "ui/Browser.h"
#include "ui/DragPayload.h"

namespace linus::ui
{

// ------------------------------------------------------------------------------------------------
// Library tree
// ------------------------------------------------------------------------------------------------

class Browser::LibraryTree final : public juce::Component, private juce::TextEditor::Listener
{
public:
    LibraryTree (Browser& b, UiContext& c) : browser (b), ctx (c)
    {
        search.setTextToShowWhenEmpty ("Search instruments", colours::faint);
        search.setFont (Fonts::body (13.0f));
        search.addListener (this);
        search.setTooltip ("Words separated by spaces match any word, '+' requires all words, or use a regular expression (F-21)");
        addAndMakeVisible (search);
        categoryBox.setTooltip ("Show the instruments of one category. Library > Library browser shows every category side by side.");
        categoryBox.onChange = [this] { rebuild(); };
        addAndMakeVisible (categoryBox);

        tree.setRootItemVisible (false);
        tree.setDefaultOpenness (false);
        tree.setIndentSize (16);
        tree.setMultiSelectEnabled (true);
        tree.setColour (juce::TreeView::backgroundColourId, colours::panel);
        addAndMakeVisible (tree);

        addButton.setTooltip ("Scan a folder or file into the library (F-21)");
        addButton.onClick = [this] { browser.addInstrumentsFromDisk(); };
        newFolder.setTooltip ("Create a library folder");
        newFolder.onClick = [this] { askNewFolder (selectedDirectory()); };
        moreButton.onClick = [this] { showMoreMenu(); };
        for (auto* b2 : { &addButton, &newFolder, &moreButton }) addAndMakeVisible (b2);
        rebuild();
    }

    ~LibraryTree() override { tree.setRootItem (nullptr); }

    void resized() override
    {
        auto r = getLocalBounds().reduced (10, 8);
        search.setBounds (r.removeFromTop (30));
        r.removeFromTop (6);
        categoryBox.setBounds (r.removeFromTop (26));
        r.removeFromTop (6);
        auto buttons = r.removeFromBottom (28);
        moreButton.setBounds (buttons.removeFromRight (32));
        buttons.removeFromRight (6);
        newFolder.setBounds (buttons.removeFromRight (92));
        buttons.removeFromRight (6);
        addButton.setBounds (buttons);
        r.removeFromBottom (4);
        statusArea = r.removeFromBottom (18);
        tree.setBounds (r);
    }

    void paint (juce::Graphics& g) override
    {
        g.setColour (colours::faint);
        g.setFont (Fonts::body (11.0f));
        g.drawText (statusText, statusArea, juce::Justification::centredLeft, true);
    }

    void setStatusText (const juce::String& t) { statusText = t; repaint (statusArea); }

    /** "All categories (n)" and each category with its count; ids are category + 2. */
    void refreshCategories()
    {
        const int sel = categoryBox.getSelectedId();
        const auto counts = ctx.services().library().categoryCounts();
        int total = 0;
        for (auto n : counts) total += n;
        categoryBox.clear (juce::dontSendNotification);
        categoryBox.addItem ("All categories  (" + juce::String (total) + ")", 1);
        categoryBox.addSeparator();
        for (int i = 0; i < kNumCategories; ++i)
            categoryBox.addItem (categoryName (categoryAt (i)) + "  (" + juce::String (counts[(size_t) i]) + ")", i + 2);
        categoryBox.setSelectedId (sel > 0 ? sel : 1, juce::dontSendNotification);
    }

    void rebuild()
    {
        refreshCategories();
        const int cat = categoryBox.getSelectedId() - 2;
        const bool filtered = search.getText().trim().isNotEmpty() || cat >= 0;
        auto openness = tree.getOpennessState (true);
        tree.setRootItem (nullptr);
        if (filtered)
        {
            LibraryQuery q;
            q.name = search.getText().trim();
            q.category = cat;
            root = std::make_unique<ResultsItem> (*this, ctx.services().library().find ("/", q));
        }
        else root = std::make_unique<DirItem> (*this, "/");
        tree.setRootItem (root.get());
        root->setOpen (true);
        if (openness != nullptr && ! filtered) tree.restoreOpennessState (*openness, true);
        const int n = ctx.services().library().instrumentCount();
        if (cat >= 0)
        {
            const int shown = root->getNumSubItems();
            setStatusText (juce::String (shown) + (shown == 1 ? " instrument" : " instruments") + " in " + categoryName (categoryAt (cat)));
        }
        else
            setStatusText (n == 0 ? "Library is empty. Add instruments to get started."
                                  : juce::String (n) + (n == 1 ? " instrument" : " instruments") + " in library");
    }

    juce::String selectedDirectory()
    {
        if (auto* item = tree.getSelectedItem (0))
        {
            if (auto* d = dynamic_cast<DirItem*> (item)) return d->path;
            if (auto* i = dynamic_cast<InstrumentItem*> (item)) return i->inst.directory;
        }
        return "/";
    }

    bool keyPressed (const juce::KeyPress& k) override
    {
        const bool cmd = k.getModifiers().isCommandDown();
        if (cmd && k.getKeyCode() == 'F') { search.grabKeyboardFocus(); return true; }
        if (cmd && k.getKeyCode() == 'C') { copySelection (false); return true; }
        if (cmd && k.getKeyCode() == 'X') { copySelection (true); return true; }
        if (cmd && k.getKeyCode() == 'V') { paste (selectedDirectory()); return true; }
        if (k.getKeyCode() == juce::KeyPress::F2Key) { renameSelected(); return true; }
        if (k.getKeyCode() == juce::KeyPress::deleteKey) { removeSelected(); return true; }
        if (k.getKeyCode() == juce::KeyPress::returnKey)
        {
            if (auto* i = dynamic_cast<InstrumentItem*> (tree.getSelectedItem (0)))
                ctx.loadIntoChannel (ctx.selectedChannel(), i->inst.file, i->inst.index);
            return true;
        }
        return false;
    }

    struct InstrumentItem;
    struct DirItem final : public juce::TreeViewItem
    {
        DirItem (LibraryTree& o, juce::String p) : owner (o), path (std::move (p)) {}
        bool mightContainSubItems() override { return true; }
        juce::String getUniqueName() const override { return path; }
        int getItemHeight() const override { return 26; }
        void itemOpennessChanged (bool open) override
        {
            if (! open || getNumSubItems() > 0) return;
            auto& lib = owner.ctx.services().library();
            for (auto& d : lib.listDirectories (path, false)) addSubItem (new DirItem (owner, d));
            for (auto& i : lib.listInstruments (path, false)) addSubItem (new InstrumentItem (owner, i));
        }
        void paintItem (juce::Graphics& g, int w, int h) override
        {
            if (isSelected()) { g.setColour (colours::selected); g.fillRoundedRectangle (0, 1, (float) w, (float) h - 2, 3.0f); }
            g.setColour (colours::dim);
            g.drawRoundedRectangle (4.0f, (float) h * 0.5f - 5.0f, 13.0f, 10.0f, 2.0f, 1.4f);
            g.setColour (colours::text);
            g.setFont (Fonts::body (13.0f));
            g.drawText (path.fromLastOccurrenceOf ("/", false, false), 24, 0, w - 26, h, juce::Justification::centredLeft, true);
        }
        void itemClicked (const juce::MouseEvent& e) override
        {
            if (! e.mods.isPopupMenu()) return;
            juce::PopupMenu m;
            m.addItem ("New folder...", [this] { owner.askNewFolder (path); });
            m.addItem ("Add instruments here...", [this] { owner.browser.addInstrumentsFromDisk(); });
            m.addItem ("Paste", owner.clipboard.size() > 0, false, [this] { owner.paste (path); });
            m.addSeparator();
            m.addItem ("Rename (F2)", path != "/", false, [this] { owner.renameDirectory (path); });
            m.addItem ("Edit description...", [this] { owner.editDirectoryDescription (path); });
            m.addItem ("Remove folder", path != "/", false, [this] { owner.removeDirectory (path); });
            m.showMenuAsync (juce::PopupMenu::Options().withMousePosition());
        }
        juce::String getTooltip() override { return owner.ctx.services().library().directoryInfo (path).description; }
        LibraryTree& owner;
        juce::String path;
    };

    struct InstrumentItem final : public juce::TreeViewItem
    {
        InstrumentItem (LibraryTree& o, LibraryInstrument i) : owner (o), inst (std::move (i)) {}
        bool mightContainSubItems() override { return false; }
        juce::String getUniqueName() const override { return "#" + juce::String (inst.id); }
        int getItemHeight() const override { return 26; }
        void paintItem (juce::Graphics& g, int w, int h) override
        {
            if (isSelected())
            {
                g.setColour (colours::selected);
                g.fillRoundedRectangle (0, 1, (float) w, (float) h - 2, 3.0f);
                g.setColour (colours::amberDim);
                g.drawRoundedRectangle (0.5f, 1.5f, (float) w - 1, (float) h - 3, 3.0f, 1.0f);
            }
            const bool lost = ! inst.file.existsAsFile();
            g.setColour (lost ? colours::red : colours::text);
            g.setFont (Fonts::body (13.0f));
            g.drawText (inst.name, 8, 0, w - 54, h, juce::Justification::centredLeft, true);
            auto badge = juce::Rectangle<float> ((float) w - 40, (float) h * 0.5f - 8, 34, 16);
            const auto fam = inst.formatFamily.toUpperCase();
            const auto col = fam == "GIG" ? juce::Colour (0xffe9c27a) : fam == "SFZ" ? juce::Colour (0xff7fd1c9) : juce::Colour (0xffb9a7f0);
            g.setColour (col.withAlpha (0.45f));
            g.drawRoundedRectangle (badge, 3.0f, 1.0f);
            g.setColour (col);
            g.setFont (Fonts::body (9.5f));
            g.drawText (fam, badge, juce::Justification::centred);
        }
        void itemDoubleClicked (const juce::MouseEvent&) override { owner.ctx.loadIntoChannel (owner.ctx.selectedChannel(), inst.file, inst.index); }
        void itemClicked (const juce::MouseEvent& e) override
        {
            if (! e.mods.isPopupMenu()) return;
            if (! isSelected()) setSelected (true, true);
            owner.browser.showInstrumentMenu (inst.name, inst.file, inst.index, inst.id, [this] (juce::PopupMenu& m)
            {
                m.addSeparator();
                m.addItem ("Cut (Ctrl+X)", [this] { owner.copySelection (true); });
                m.addItem ("Copy (Ctrl+C)", [this] { owner.copySelection (false); });
                m.addItem ("Paste (Ctrl+V)", owner.clipboard.size() > 0, false, [this] { owner.paste (inst.directory); });
                m.addItem ("Rename (F2)", [this] { owner.renameSelected(); });
                m.addItem ("Edit description...", [this] { owner.editInstrumentDescription (inst.id); });
                m.addItem ("Remove from library (Del)", [this] { owner.removeSelected(); });
            });
        }
        juce::String getTooltip() override
        {
            juce::String t = inst.file.getFullPathName();
            if (inst.description.isNotEmpty()) t << "\n" << inst.description;
            if (inst.product.isNotEmpty()) t << "\nProduct: " << inst.product;
            if (! inst.file.existsAsFile()) t << "\nFile is missing. Use Find lost files to relink it.";
            return t;
        }
        juce::var getDragSourceDescription() override { return "instrument:" + juce::String (inst.id); }
        LibraryTree& owner;
        LibraryInstrument inst;
    };

    struct ResultsItem final : public juce::TreeViewItem
    {
        ResultsItem (LibraryTree& o, std::vector<LibraryInstrument> r) : owner (o)
        {
            for (auto& i : r) addSubItem (new InstrumentItem (owner, i));
        }
        bool mightContainSubItems() override { return true; }
        void paintItem (juce::Graphics&, int, int) override {}
        LibraryTree& owner;
    };

    // ---- actions
    void askNewFolder (const juce::String& parent)
    {
        auto* w = new juce::AlertWindow ("New library folder", "Inside " + parent, juce::MessageBoxIconType::NoIcon);
        w->addTextEditor ("name", "New folder");
        w->addButton ("Create", 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        w->enterModalState (true, juce::ModalCallbackFunction::create ([this, w, parent] (int r)
        {
            if (r == 1 && ! ctx.services().library().addDirectory (parent + "/" + w->getTextEditorContents ("name").replaceCharacter ('/', '-')))
                ctx.setStatus ("A folder with that name already exists");
            ctx.services().library().save();
        }), true);
    }

    void renameDirectory (const juce::String& path)
    {
        auto* w = new juce::AlertWindow ("Rename folder", path, juce::MessageBoxIconType::NoIcon);
        w->addTextEditor ("name", path.fromLastOccurrenceOf ("/", false, false));
        w->addButton ("Rename", 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        w->enterModalState (true, juce::ModalCallbackFunction::create ([this, w, path] (int r)
        {
            if (r == 1) ctx.services().library().renameDirectory (path, w->getTextEditorContents ("name"));
        }), true);
    }

    void editDirectoryDescription (const juce::String& path)
    {
        auto* w = new juce::AlertWindow ("Folder description", path, juce::MessageBoxIconType::NoIcon);
        w->addTextEditor ("d", ctx.services().library().directoryInfo (path).description);
        w->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        w->enterModalState (true, juce::ModalCallbackFunction::create ([this, w, path] (int r)
        {
            if (r == 1) ctx.services().library().setDirectoryDescription (path, w->getTextEditorContents ("d"));
        }), true);
    }

    void editInstrumentDescription (int id)
    {
        LibraryInstrument in;
        if (! ctx.services().library().getInstrument (id, in)) return;
        auto* w = new juce::AlertWindow ("Instrument details", in.name, juce::MessageBoxIconType::NoIcon);
        w->addTextEditor ("d", in.description, "Description");
        w->addTextEditor ("k", in.keywords, "Keywords (separated by ; )");
        w->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        w->enterModalState (true, juce::ModalCallbackFunction::create ([this, w, id] (int r)
        {
            if (r != 1) return;
            ctx.services().library().setInstrumentDescription (id, w->getTextEditorContents ("d"));
            ctx.services().library().setInstrumentKeywords (id, w->getTextEditorContents ("k"));
        }), true);
    }

    void removeDirectory (const juce::String& path)
    {
        juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, "Remove folder",
            "Remove \"" + path + "\" and everything in it from the library? Your files on disk are not touched.", "Remove", "Cancel", nullptr,
            juce::ModalCallbackFunction::create ([this, path] (int r) { if (r == 1) ctx.services().library().removeDirectory (path, true); }));
    }

    std::vector<int> selectedInstrumentIds()
    {
        std::vector<int> ids;
        for (int i = 0; i < tree.getNumSelectedItems(); ++i)
            if (auto* it = dynamic_cast<InstrumentItem*> (tree.getSelectedItem (i))) ids.push_back (it->inst.id);
        return ids;
    }

    void copySelection (bool cut)
    {
        clipboard = selectedInstrumentIds();
        clipboardIsCut = cut;
        ctx.setStatus (juce::String ((int) clipboard.size()) + (cut ? " instrument(s) cut" : " instrument(s) copied"));
    }

    void paste (const juce::String& dir)
    {
        auto& lib = ctx.services().library();
        for (int id : clipboard) { if (clipboardIsCut) lib.moveInstrument (id, dir); else lib.copyInstrument (id, dir); }
        if (clipboardIsCut) clipboard.clear();
        lib.save();
    }

    void renameSelected()
    {
        auto* it = dynamic_cast<InstrumentItem*> (tree.getSelectedItem (0));
        if (it == nullptr)
        {
            if (auto* d = dynamic_cast<DirItem*> (tree.getSelectedItem (0))) renameDirectory (d->path);
            return;
        }
        auto* w = new juce::AlertWindow ("Rename instrument", it->inst.file.getFileName(), juce::MessageBoxIconType::NoIcon);
        w->addTextEditor ("name", it->inst.name);
        w->addButton ("Rename", 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        const int id = it->inst.id;
        w->enterModalState (true, juce::ModalCallbackFunction::create ([this, w, id] (int r)
        {
            if (r == 1) { ctx.services().library().renameInstrument (id, w->getTextEditorContents ("name")); ctx.services().library().save(); }
        }), true);
    }

    void removeSelected()
    {
        const auto ids = selectedInstrumentIds();
        if (ids.empty()) return;
        for (int id : ids) ctx.services().library().removeInstrument (id);
        ctx.services().library().save();
        ctx.setStatus (juce::String ((int) ids.size()) + " instrument(s) removed from the library (files kept)");
    }

    void showMoreMenu()
    {
        juce::PopupMenu m;
        m.addItem ("Library browser...", [this] { ctx.showLibraryBrowser (0); });
        m.addItem ("Bulk import with automatic categories...", [this] { ctx.showLibraryBrowser (1); });
        m.addSeparator();
        m.addItem ("Find lost files", [this]
        {
            const auto lost = ctx.services().library().findLostFiles();
            if (lost.empty()) { ctx.setStatus ("No lost files: every instrument file exists"); return; }
            juce::String list;
            for (auto& l : lost) list << l.name << "  (" << l.file.getFullPathName() << ")\n";
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, juce::String ((int) lost.size()) + " lost file(s)",
                list + "\nRight-click an instrument and choose Relink to point it at the file's new location.");
        });
        m.addItem ("Relink a moved file...", [this]
        {
            browser.chooser = std::make_unique<juce::FileChooser> ("Old location of the file (pick any file with the same name)", juce::File(), "*.sfz;*.sf2;*.gig");
            const auto lost = ctx.services().library().findLostFiles();
            if (lost.empty()) { ctx.setStatus ("No lost files"); return; }
            auto old = lost.front().file;
            browser.chooser = std::make_unique<juce::FileChooser> ("Where is " + old.getFileName() + " now?", juce::File(), "*" + old.getFileExtension());
            browser.chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this, old] (const juce::FileChooser& fc)
            {
                if (fc.getResult() == juce::File()) return;
                const int n = ctx.services().library().relinkFile (old, fc.getResult());
                ctx.services().library().save();
                ctx.setStatus ("Relinked " + juce::String (n) + " instrument(s)");
            });
        });
        m.addSeparator();
        m.addItem ("Show library file", [this] { ctx.services().library().getStorageFile().revealToUser(); });
        m.addItem ("Reset library...", [this]
        {
            juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::WarningIcon, "Reset library",
                "Remove every folder and instrument from the library? Your files on disk are not touched.", "Reset", "Cancel", nullptr,
                juce::ModalCallbackFunction::create ([this] (int r) { if (r == 1) { ctx.services().library().format(); ctx.services().library().save(); } }));
        });
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&moreButton));
    }

    void textEditorTextChanged (juce::TextEditor&) override { rebuild(); }

    Browser& browser;
    UiContext& ctx;
    juce::TextEditor search;
    juce::ComboBox categoryBox;
    juce::TreeView tree;
    std::unique_ptr<juce::TreeViewItem> root;
    juce::TextButton addButton { "+ Add instruments" }, newFolder { "New folder" }, moreButton { "..." };
    juce::Rectangle<int> statusArea;
    juce::String statusText;
    std::vector<int> clipboard;
    bool clipboardIsCut = false;
};

// ------------------------------------------------------------------------------------------------
// Favourites
// ------------------------------------------------------------------------------------------------

class Browser::FavouritesPanel final : public juce::Component, private juce::ListBoxModel
{
public:
    FavouritesPanel (Browser& b, UiContext& c) : browser (b), ctx (c)
    {
        lists.onChange = [this] { list.updateContent(); list.repaint(); };
        newList.onClick = [this]
        {
            auto* w = new juce::AlertWindow ("New favourites list", {}, juce::MessageBoxIconType::NoIcon);
            w->addTextEditor ("name", "My instruments", "Name");
            w->addTextEditor ("desc", {}, "Description");
            w->addButton ("Create", 1, juce::KeyPress (juce::KeyPress::returnKey));
            w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            w->enterModalState (true, juce::ModalCallbackFunction::create ([this, w] (int r)
            {
                if (r != 1) return;
                const int i = ctx.services().favourites().addList (w->getTextEditorContents ("name"), w->getTextEditorContents ("desc"));
                ctx.services().favourites().save();
                refresh();
                lists.setSelectedId (i + 1);
            }), true);
        };
        moreButton.onClick = [this]
        {
            juce::PopupMenu m;
            const int l = lists.getSelectedId() - 1;
            m.addItem ("Rename list...", l >= 0, false, [this, l]
            {
                auto* w = new juce::AlertWindow ("Rename list", {}, juce::MessageBoxIconType::NoIcon);
                w->addTextEditor ("name", ctx.services().favourites().lists()[(size_t) l].name);
                w->addButton ("Rename", 1, juce::KeyPress (juce::KeyPress::returnKey));
                w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
                w->enterModalState (true, juce::ModalCallbackFunction::create ([this, w, l] (int r)
                {
                    if (r == 1) { ctx.services().favourites().renameList (l, w->getTextEditorContents ("name")); ctx.services().favourites().save(); }
                }), true);
            });
            m.addItem ("Move list up", l > 0, false, [this, l] { ctx.services().favourites().moveList (l, -1); ctx.services().favourites().save(); });
            m.addItem ("Move list down", l >= 0, false, [this, l] { ctx.services().favourites().moveList (l, 1); ctx.services().favourites().save(); });
            m.addItem ("Delete list", l >= 0, false, [this, l] { ctx.services().favourites().removeList (l); ctx.services().favourites().save(); });
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&moreButton));
        };
        list.setModel (this);
        list.setRowHeight (28);
        list.setColour (juce::ListBox::backgroundColourId, colours::panel);
        list.setMultipleSelectionEnabled (false);
        for (auto* comp : std::initializer_list<juce::Component*> { &lists, &newList, &moreButton, &list }) addAndMakeVisible (comp);
        refresh();
    }

    void refresh()
    {
        const int sel = lists.getSelectedId();
        lists.clear (juce::dontSendNotification);
        auto& f = ctx.services().favourites();
        for (int i = 0; i < (int) f.lists().size(); ++i) lists.addItem (f.lists()[(size_t) i].name, i + 1);
        lists.setSelectedId (juce::jlimit (f.lists().empty() ? 0 : 1, (int) f.lists().size(), sel == 0 ? 1 : sel), juce::dontSendNotification);
        list.updateContent();
        list.repaint();
    }

    const Favourites::List* currentList() const
    {
        const int l = lists.getSelectedId() - 1;
        auto& all = const_cast<UiContext&> (ctx).services().favourites().lists();
        return juce::isPositiveAndBelow (l, (int) all.size()) ? &all[(size_t) l] : nullptr;
    }

    int getNumRows() override { auto* l = currentList(); return l ? (int) l->items.size() : 0; }
    juce::var getDragSourceDescription (const juce::SparseSet<int>& rows) override
    {
        auto* l = currentList();
        if (l == nullptr || rows.isEmpty() || rows[0] >= (int) l->items.size()) return {};
        auto& it = l->items[(size_t) rows[0]];
        return makeFileDragDescription (it.file, it.index);
    }

    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
    {
        auto* l = currentList();
        if (l == nullptr || row >= (int) l->items.size()) return;
        auto& it = l->items[(size_t) row];
        if (selected) { g.setColour (colours::selected); g.fillRoundedRectangle (2, 1, (float) w - 4, (float) h - 2, 3.0f); }
        g.setColour (it.file.existsAsFile() ? colours::text : colours::red);
        g.setFont (Fonts::body (13.0f));
        g.drawText (it.name, 12, 0, w - 60, h, juce::Justification::centredLeft, true);
        g.setColour (colours::faint);
        g.setFont (Fonts::body (10.0f));
        g.drawText (it.file.getFileExtension().substring (1).toUpperCase(), w - 50, 0, 40, h, juce::Justification::centredRight);
    }

    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override { loadRow (row); }

    void loadRow (int row)
    {
        if (auto* l = currentList(); l && row < (int) l->items.size())
            ctx.loadIntoChannel (ctx.selectedChannel(), l->items[(size_t) row].file, l->items[(size_t) row].index);
    }

    void listBoxItemClicked (int row, const juce::MouseEvent& e) override
    {
        if (! e.mods.isPopupMenu()) return;
        auto* l = currentList();
        if (l == nullptr || row >= (int) l->items.size()) return;
        const auto it = l->items[(size_t) row];
        const int li = lists.getSelectedId() - 1;
        browser.showInstrumentMenu (it.name, it.file, it.index, -1, [this, li, row] (juce::PopupMenu& m)
        {
            m.addSeparator();
            m.addItem ("Move up (Alt+Up)", [this, li, row] { move (li, row, -1); });
            m.addItem ("Move down (Alt+Down)", [this, li, row] { move (li, row, 1); });
            m.addItem ("Move to top (Alt+Shift+Up)", [this, li, row] { move (li, row, -row); });
            m.addItem ("Remove from list", [this, li, row] { ctx.services().favourites().removeItem (li, row); ctx.services().favourites().save(); });
        });
    }

    void move (int li, int row, int delta)
    {
        ctx.services().favourites().moveItem (li, row, delta);
        ctx.services().favourites().save();
        list.selectRow (juce::jlimit (0, getNumRows() - 1, row + delta));
    }

    bool keyPressed (const juce::KeyPress& k) override
    {
        const int row = list.getSelectedRow();
        const int li = lists.getSelectedId() - 1;
        if (row < 0 || li < 0) return false;
        if (k.getModifiers().isAltDown() && k.getKeyCode() == juce::KeyPress::upKey)   { move (li, row, k.getModifiers().isShiftDown() ? -row : -1); return true; }
        if (k.getModifiers().isAltDown() && k.getKeyCode() == juce::KeyPress::downKey) { move (li, row, k.getModifiers().isShiftDown() ? getNumRows() : 1); return true; }
        if (k.getKeyCode() == juce::KeyPress::returnKey) { loadRow (row); return true; }
        return false;
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (10, 8);
        auto top = r.removeFromTop (30);
        moreButton.setBounds (top.removeFromRight (32));
        top.removeFromRight (6);
        newList.setBounds (top.removeFromRight (80));
        top.removeFromRight (6);
        lists.setBounds (top);
        r.removeFromTop (6);
        list.setBounds (r);
    }

    Browser& browser;
    UiContext& ctx;
    juce::ComboBox lists;
    juce::TextButton newList { "New list" }, moreButton { "..." };
    juce::ListBox list;
};

// ------------------------------------------------------------------------------------------------
// Maps
// ------------------------------------------------------------------------------------------------

class Browser::MapsPanel final : public juce::Component, private juce::ListBoxModel
{
public:
    MapsPanel (Browser& b, UiContext& c) : browser (b), ctx (c)
    {
        mapsBox.onChange = [this] { refreshEntries(); };
        newMap.onClick = [this]
        {
            auto* w = new juce::AlertWindow ("New MIDI instrument map", "Program changes on channels using this map switch instruments.", juce::MessageBoxIconType::NoIcon);
            w->addTextEditor ("name", "General MIDI");
            w->addButton ("Create", 1, juce::KeyPress (juce::KeyPress::returnKey));
            w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            w->enterModalState (true, juce::ModalCallbackFunction::create ([this, w] (int r)
            {
                if (r == 1) { const int id = ctx.sampler().addMap (w->getTextEditorContents ("name")).value; refresh(); mapsBox.setSelectedId (id + 1); }
            }), true);
        };
        addEntry.setTooltip ("Map an instrument file to a bank and program");
        addEntry.onClick = [this]
        {
            browser.chooser = std::make_unique<juce::FileChooser> ("Choose an instrument to map", juce::File(), "*.sfz;*.sf2");
            browser.chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc)
            {
                if (fc.getResult() != juce::File()) browser.askAddToMap (fc.getResult().getFileNameWithoutExtension(), fc.getResult(), 0);
            });
        };
        moreButton.onClick = [this]
        {
            const int id = mapsBox.getSelectedId() - 1;
            juce::PopupMenu m;
            m.addItem ("Set as default map", id >= 0, false, [this, id] { ctx.sampler().maps().setDefaultMap (id); ctx.sampler().notify (SamplerEvent::Type::mapInfo, id); });
            m.addItem ("Rename map...", id >= 0, false, [this, id]
            {
                auto* w = new juce::AlertWindow ("Rename map", {}, juce::MessageBoxIconType::NoIcon);
                w->addTextEditor ("name", ctx.sampler().maps().get (id)->name);
                w->addButton ("Rename", 1, juce::KeyPress (juce::KeyPress::returnKey));
                w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
                w->enterModalState (true, juce::ModalCallbackFunction::create ([this, w, id] (int r)
                {
                    if (r == 1) { ctx.sampler().maps().renameMap (id, w->getTextEditorContents ("name")); ctx.sampler().notify (SamplerEvent::Type::mapInfo, id); }
                }), true);
            });
            m.addItem ("Clear entries", id >= 0, false, [this, id] { ctx.sampler().maps().clear (id); ctx.sampler().notify (SamplerEvent::Type::mapInfo, id); });
            m.addItem ("Delete map", id >= 0, false, [this, id] { ctx.sampler().removeMap (id); });
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&moreButton));
        };
        list.setModel (this);
        list.setRowHeight (40);
        list.setColour (juce::ListBox::backgroundColourId, colours::panel);
        for (auto* comp : std::initializer_list<juce::Component*> { &mapsBox, &newMap, &moreButton, &list, &addEntry }) addAndMakeVisible (comp);
        refresh();
    }

    void refresh()
    {
        const int sel = mapsBox.getSelectedId();
        mapsBox.clear (juce::dontSendNotification);
        auto& maps = ctx.sampler().maps();
        for (int id : maps.ids())
            mapsBox.addItem (maps.get (id)->name + (maps.defaultMap() == id ? "  (default)" : ""), id + 1);
        if (mapsBox.indexOfItemId (sel) >= 0) mapsBox.setSelectedId (sel, juce::dontSendNotification);
        else if (mapsBox.getNumItems() > 0) mapsBox.setSelectedItemIndex (0, juce::dontSendNotification);
        refreshEntries();
    }

    void refreshEntries()
    {
        entries.clear();
        if (auto* m = ctx.sampler().maps().get (mapsBox.getSelectedId() - 1))
            for (auto& [k, e] : m->entries) entries.push_back ({ k.first, k.second, e });
        list.updateContent();
        list.repaint();
        repaint();
    }

    int getNumRows() override { return (int) entries.size(); }

    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
    {
        if (row >= (int) entries.size()) return;
        auto& [bank, prog, e] = entries[(size_t) row];
        if (selected) { g.setColour (colours::selected); g.fillRoundedRectangle (2, 1, (float) w - 4, (float) h - 2, 3.0f); }
        g.setColour (colours::amber);
        g.setFont (Fonts::lcd (12.0f));
        g.drawText (juce::String (bank) + ":" + juce::String (prog).paddedLeft ('0', 3), 10, 4, 90, 16, juce::Justification::left);
        g.setColour (colours::text);
        g.setFont (Fonts::body (13.0f));
        g.drawText (e.name.isNotEmpty() ? e.name : e.file.getFileNameWithoutExtension(), 100, 4, w - 110, 16, juce::Justification::left, true);
        g.setColour (colours::faint);
        g.setFont (Fonts::body (10.5f));
        const juce::String mode = e.mode == LoadMode::persistent ? "Persistent" : e.mode == LoadMode::onDemandHold ? "Hold" : "On demand";
        g.drawText (mode + "  vol " + juce::String (e.volume, 2) + "  " + e.file.getFileName(), 10, 21, w - 20, 14, juce::Justification::left, true);
    }

    void listBoxItemClicked (int row, const juce::MouseEvent& e) override
    {
        if (! e.mods.isPopupMenu() || row >= (int) entries.size()) return;
        const int id = mapsBox.getSelectedId() - 1;
        auto [bank, prog, entry] = entries[(size_t) row];
        juce::PopupMenu m;
        m.addItem ("Load into selected channel", [this, entry = entry] { ctx.loadIntoChannel (ctx.selectedChannel(), entry.file, entry.index); });
        m.addItem ("Remove entry", [this, id, bank = bank, prog = prog] { ctx.sampler().unmapInstrument (id, bank, prog); });
        m.showMenuAsync (juce::PopupMenu::Options().withMousePosition());
    }

    void paint (juce::Graphics& g) override
    {
        if (ctx.sampler().maps().ids().empty())
        {
            g.setColour (colours::dim);
            g.setFont (Fonts::body (12.5f));
            g.drawFittedText ("No maps yet. Create one, add instruments to it, then choose it in a channel's options. "
                              "Bank select and program change messages will switch instruments.",
                              list.getBounds().reduced (8), juce::Justification::topLeft, 6);
        }
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (10, 8);
        auto top = r.removeFromTop (30);
        moreButton.setBounds (top.removeFromRight (32));
        top.removeFromRight (6);
        newMap.setBounds (top.removeFromRight (80));
        top.removeFromRight (6);
        mapsBox.setBounds (top);
        r.removeFromTop (6);
        addEntry.setBounds (r.removeFromBottom (28));
        r.removeFromBottom (6);
        list.setBounds (r);
    }

    Browser& browser;
    UiContext& ctx;
    juce::ComboBox mapsBox;
    juce::TextButton newMap { "New map" }, moreButton { "..." }, addEntry { "+ Map an instrument" };
    juce::ListBox list;
    std::vector<std::tuple<int, int, MapEntry>> entries;
};

// ------------------------------------------------------------------------------------------------
// Browser
// ------------------------------------------------------------------------------------------------

Browser::Browser (UiContext& c) : ctx (c)
{
    const char* names[] = { "Library", "Favourites", "Maps" };
    for (int i = 0; i < 3; ++i)
    {
        tabButtons[i].setButtonText (names[i]);
        tabButtons[i].setClickingTogglesState (false);
        tabButtons[i].onClick = [this, i] { showTab (i); };
        addAndMakeVisible (tabButtons[i]);
    }
    library = std::make_unique<LibraryTree> (*this, ctx);
    favourites = std::make_unique<FavouritesPanel> (*this, ctx);
    maps = std::make_unique<MapsPanel> (*this, ctx);
    addChildComponent (*library);
    addChildComponent (*favourites);
    addChildComponent (*maps);
    ctx.services().library().addChangeListener (this);
    ctx.services().favourites().addChangeListener (this);
    ctx.sampler().addListener (this);
    showTab (0);
}

Browser::~Browser()
{
    ctx.services().library().removeChangeListener (this);
    ctx.services().favourites().removeChangeListener (this);
    ctx.sampler().removeListener (this);
}

void Browser::showTab (int index)
{
    current = index;
    library->setVisible (index == 0);
    favourites->setVisible (index == 1);
    maps->setVisible (index == 2);
    repaint();
}

void Browser::focusSearch() { showTab (0); library->search.grabKeyboardFocus(); }

void Browser::paint (juce::Graphics& g)
{
    g.fillAll (colours::panel);
    g.setColour (juce::Colours::black);
    g.fillRect (getLocalBounds().removeFromRight (1));
    auto tabs = getLocalBounds().removeFromTop (34);
    g.fillRect (tabs.removeFromBottom (1));
    const int w = getWidth() / 3;
    g.setColour (colours::unit);
    g.fillRect (current * w, 0, w, 33);
    g.setColour (colours::amber);
    g.fillRect (current * w, 31, w, 2);
    for (int i = 0; i < 3; ++i)
    {
        g.setColour (i == current ? colours::text : colours::dim);
        g.setFont (Fonts::body (13.0f));
        g.drawText (tabButtons[i].getButtonText(), i * w, 0, w, 33, juce::Justification::centred);
        if (i > 0) { g.setColour (juce::Colours::black); g.fillRect (i * w, 0, 1, 33); }
    }
}

void Browser::resized()
{
    auto r = getLocalBounds().withTrimmedRight (1);
    auto tabs = r.removeFromTop (34);
    const int w = getWidth() / 3;
    for (int i = 0; i < 3; ++i) { tabButtons[i].setBounds (tabs.removeFromLeft (w)); tabButtons[i].setAlpha (0.0f); }
    library->setBounds (r);
    favourites->setBounds (r);
    maps->setBounds (r);
}

void Browser::addInstrumentsFromDisk()
{
    chooser = std::make_unique<juce::FileChooser> ("Add instruments: choose a folder (or an instrument file)", juce::File(), "*.sfz;*.sf2;*.gig");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories | juce::FileBrowserComponent::canSelectFiles,
        [this] (const juce::FileChooser& fc)
        {
            const auto src = fc.getResult();
            if (src == juce::File()) return;
            const auto dir = library->selectedDirectory();
            auto start = [this, src, dir] (ScanMode mode, bool fileAsDir)
            {
                scanJob = ctx.services().library().addInstruments (dir, src, mode, fileAsDir, -1, true);
                ctx.setStatus ("Scanning " + src.getFileName() + "...");
                startTimerHz (10);
            };
            if (src.existsAsFile()) { start (ScanMode::flat, false); return; }
            juce::PopupMenu m;
            m.addSectionHeader ("Add \"" + src.getFileName() + "\" to " + dir);
            m.addItem ("Keep the folder structure (recursive)", [start] { start (ScanMode::recursive, false); });
            m.addItem ("Everything into one folder (flat)", [start] { start (ScanMode::flat, false); });
            m.addItem ("One folder per file", [start] { start (ScanMode::flat, true); });
            m.addItem ("Top folder only", [start] { start (ScanMode::nonRecursive, false); });
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (library.get()));
        });
}

void Browser::timerCallback()
{
    if (scanJob < 0) { stopTimer(); return; }
    const auto info = ctx.services().library().jobInfo (scanJob);
    if (info.finished)
    {
        stopTimer();
        scanJob = -1;
        ctx.setStatus ("Scan finished: " + juce::String (info.added) + " instrument(s) added" + (info.failed > 0 ? ", " + juce::String (info.failed) + " file(s) skipped" : juce::String()));
        library->rebuild();
        return;
    }
    library->setStatusText ("Scanning " + juce::String (info.filesScanned) + " / " + juce::String (info.filesTotal) + " files (" + juce::String (info.status) + "%)");
}

void Browser::showInstrumentMenu (const juce::String& name, const juce::File& file, int index, int libraryId, std::function<void (juce::PopupMenu&)> extra)
{
    juce::ignoreUnused (libraryId);
    juce::PopupMenu load;
    for (int ch : ctx.sampler().channelIds())
    {
        const auto info = ctx.sampler().getChannelInfo (ch);
        load.addItem (juce::String (ch + 1).paddedLeft ('0', 2) + "  " + (info.instrumentName.isNotEmpty() ? info.instrumentName : juce::String ("Empty")),
                      [this, ch, file, index] { ctx.loadIntoChannel (ch, file, index); });
    }
    load.addSeparator();
    load.addItem ("New channel", (int) ctx.sampler().channelIds().size() < kMaxChannels, false, [this, file, index] { ctx.loadIntoChannel (-1, file, index); });

    juce::PopupMenu mapsMenu;
    mapsMenu.addItem ("Choose bank and program...", [this, name, file, index] { askAddToMap (name, file, index); });

    juce::PopupMenu favs;
    auto& f = ctx.services().favourites();
    for (int i = 0; i < (int) f.lists().size(); ++i)
        favs.addItem (f.lists()[(size_t) i].name, [this, i, name, file, index]
        {
            ctx.services().favourites().addItem (i, { name, file, index });
            ctx.services().favourites().save();
            ctx.setStatus ("Added " + name + " to " + ctx.services().favourites().lists()[(size_t) i].name);
        });
    favs.addSeparator();
    favs.addItem ("New list...", [this, name, file, index]
    {
        const int i = ctx.services().favourites().addList ("Favourites");
        ctx.services().favourites().addItem (i, { name, file, index });
        ctx.services().favourites().save();
    });

    juce::PopupMenu m;
    m.addSubMenu ("Load into channel", load);
    m.addSubMenu ("Add to MIDI map", mapsMenu);
    m.addSubMenu ("Add to favourites", favs);
    if (extra) extra (m);
    m.addSeparator();
    m.addItem ("Show in file browser", file.existsAsFile(), false, [file] { file.revealToUser(); });
    m.showMenuAsync (juce::PopupMenu::Options().withMousePosition());
}

void Browser::askAddToMap (const juce::String& name, const juce::File& file, int index)
{
    if (ctx.sampler().maps().ids().empty()) ctx.sampler().addMap ("General MIDI");
    auto* w = new juce::AlertWindow ("Add to MIDI instrument map", name, juce::MessageBoxIconType::NoIcon);
    juce::StringArray mapNames;
    for (int id : ctx.sampler().maps().ids()) mapNames.add (ctx.sampler().maps().get (id)->name);
    w->addComboBox ("map", mapNames, "Map");
    w->addTextEditor ("bank", "0", "Bank (0-16383)");
    w->addTextEditor ("program", "0", "Program (0-127)");
    w->addComboBox ("mode", { "On demand: load when used, free when unused", "Hold: keep loaded after first use", "Persistent: load now, keep loaded" }, "Load mode");
    w->addTextEditor ("volume", "1.0", "Volume (linear)");
    w->addTextEditor ("name", name, "Name");
    w->addButton ("Add", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->enterModalState (true, juce::ModalCallbackFunction::create ([this, w, file, index] (int r)
    {
        if (r != 1) return;
        const auto ids = ctx.sampler().maps().ids();
        const int mi = w->getComboBoxComponent ("map")->getSelectedItemIndex();
        if (! juce::isPositiveAndBelow (mi, (int) ids.size())) return;
        MapEntry e;
        if (auto* l = FormatRegistry::instance().loaderFor (file)) e.engine = l->engineName();
        e.file = file;
        e.index = index;
        e.volume = w->getTextEditorContents ("volume").getFloatValue();
        const int mode = w->getComboBoxComponent ("mode")->getSelectedItemIndex();
        e.mode = mode == 2 ? LoadMode::persistent : mode == 1 ? LoadMode::onDemandHold : LoadMode::onDemand;
        e.name = w->getTextEditorContents ("name");
        auto res = ctx.sampler().mapInstrument (ids[(size_t) mi], w->getTextEditorContents ("bank").getIntValue(),
                                                w->getTextEditorContents ("program").getIntValue(), e);
        ctx.setStatus (res.failed() ? juce::String (res.message()) : "Mapped " + e.name);
        showTab (2);
    }), true);
}

void Browser::changeListenerCallback (juce::ChangeBroadcaster* source)
{
    if (source == &ctx.services().library()) library->rebuild();
    else favourites->refresh();
}

void Browser::samplerEvent (const SamplerEvent& e)
{
    using T = SamplerEvent::Type;
    if (e.type == T::mapCount || e.type == T::mapInfo || e.type == T::sessionLoaded) maps->refresh();
}

} // namespace linus::ui
