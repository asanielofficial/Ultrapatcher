#include "UpdateWindow.h"
#include "PluginProcessor.h"
#include "Updater.h"
#include "Theme.h"

namespace
{
juce::String currentVersion() { return JucePlugin_VersionString; }

class UpdateComponent final : public juce::Component, private juce::Timer
{
public:
    explicit UpdateComponent (UltrapatcherProcessor& p)
        : proc (p), progressBar (progressValue)
    {
        for (auto* c : { &titleLabel, &statusLabel })
        {
            addAndMakeVisible (*c);
            c->setJustificationType (juce::Justification::topLeft);
        }

        titleLabel.setFont (juce::FontOptions (20.0f));
        titleLabel.setText ("Ultrapatcher " + currentVersion(), juce::dontSendNotification);

        notes.setMultiLine (true);
        notes.setReadOnly (true);
        notes.setScrollbarsShown (true);
        addAndMakeVisible (notes);
        addAndMakeVisible (progressBar);
        progressBar.setVisible (false);

        autoCheck.setButtonText ("Look for updates when Ultrapatcher starts");
        autoCheck.setToggleState (proc.getCheckUpdates(), juce::dontSendNotification);
        autoCheck.onClick = [this] { proc.setCheckUpdates (autoCheck.getToggleState()); };
        addAndMakeVisible (autoCheck);

        checkButton.setButtonText ("Check now");
        installButton.setButtonText ("Download and install");
        skipButton.setButtonText ("Skip this version");
        pageButton.setButtonText ("Release page");

        checkButton.onClick = [this] { startCheck(); };
        installButton.onClick = [this] { confirmInstall(); };
        skipButton.onClick = [this]
        {
            proc.setSkippedVersion (info.tag);
            setStatus ("Version " + info.tag + " will not be offered again.");
            updateButtons();
        };
        pageButton.onClick = [this] { if (info.page.isNotEmpty()) juce::URL (info.page).launchInDefaultBrowser(); };

        for (auto* b : { &checkButton, &installButton, &skipButton, &pageButton })
            addAndMakeVisible (*b);

        setSize (560, 420);
        updateButtons();
        startCheck();
    }

    ~UpdateComponent() override { *cancelFlag = true; }

    void resized() override
    {
        auto r = getLocalBounds().reduced (16);
        titleLabel.setBounds (r.removeFromTop (30));
        statusLabel.setBounds (r.removeFromTop (44));
        auto bottom = r.removeFromBottom (30);
        r.removeFromBottom (8);
        auto checkRow = r.removeFromBottom (24);
        autoCheck.setBounds (checkRow);
        progressBar.setBounds (r.removeFromBottom (22));
        r.removeFromBottom (6);
        notes.setBounds (r);

        const int w = 128;
        checkButton.setBounds (bottom.removeFromLeft (w));
        bottom.removeFromLeft (8);
        pageButton.setBounds (bottom.removeFromLeft (w));
        installButton.setBounds (bottom.removeFromRight (w + 24));
        bottom.removeFromRight (8);
        skipButton.setBounds (bottom.removeFromRight (w));
    }

private:
    UltrapatcherProcessor& proc;
    juce::Label titleLabel, statusLabel;
    juce::TextEditor notes;
    juce::TextButton checkButton, installButton, skipButton, pageButton;
    juce::ToggleButton autoCheck;
    double progressValue = 0.0;
    juce::ProgressBar progressBar;
    std::shared_ptr<std::atomic<double>> progressShared = std::make_shared<std::atomic<double>> (0.0);
    std::shared_ptr<std::atomic<bool>> cancelFlag = std::make_shared<std::atomic<bool>> (false);
    updater::Info info;
    bool busy = false;

    void setStatus (const juce::String& text) { statusLabel.setText (text, juce::dontSendNotification); }

    void updateButtons()
    {
        checkButton.setEnabled (! busy);
        installButton.setEnabled (! busy && info.ok && info.newer && info.asset.name.isNotEmpty());
        skipButton.setEnabled (! busy && info.ok && info.newer && proc.getSkippedVersion() != info.tag);
        pageButton.setEnabled (info.page.isNotEmpty());
    }

    void startCheck()
    {
        busy = true;
        info = {};
        setStatus ("Checking for updates...");
        updateButtons();

        juce::Component::SafePointer<UpdateComponent> safe (this);

        juce::Thread::launch ([safe]
        {
            auto result = updater::check (currentVersion());

            juce::MessageManager::callAsync ([safe, result]
            {
                if (safe == nullptr)
                    return;

                safe->busy = false;
                safe->info = result;

                if (! result.ok)
                    safe->setStatus (result.error);
                else if (! result.newer)
                    safe->setStatus ("You have the newest version (" + currentVersion() + ").");
                else if (result.asset.name.isEmpty())
                    safe->setStatus (result.tag + " is available. There is no installer for how this copy is installed, so open the release page.");
                else
                    safe->setStatus (result.tag + " is available. It will be downloaded from GitHub and started for you.");

                safe->notes.setText (result.notes, false);
                safe->updateButtons();
            });
        });
    }

    void confirmInstall()
    {
        const auto flavour = updater::currentFlavour();
        const auto appImage = juce::SystemStats::getEnvironmentVariable ("APPIMAGE", {});
        const auto plan = updater::planFor (flavour, juce::File(), appImage, juce::JUCEApplicationBase::isStandaloneApp());

        juce::Component::SafePointer<UpdateComponent> safe (this);

        juce::NativeMessageBox::showAsync (
            juce::MessageBoxOptions()
                .withIconType (juce::MessageBoxIconType::QuestionIcon)
                .withTitle ("Update to " + info.tag + "?")
                .withMessage ("Download " + info.asset.name + " from\n" + info.asset.url + "\n\n" + plan.description)
                .withButton ("Update")
                .withButton ("Cancel"),
            [safe] (int result)
            {
                if (safe != nullptr && result == 0)
                    safe->runInstall();
            });
    }

    void runInstall()
    {
        busy = true;
        *cancelFlag = false;
        progressShared->store (0.0);
        progressBar.setVisible (true);
        setStatus ("Downloading " + info.asset.name + "...");
        updateButtons();
        startTimer (150);

        juce::Component::SafePointer<UpdateComponent> safe (this);
        auto cancel = cancelFlag;
        auto progress = progressShared;
        const auto asset = info.asset;

        juce::Thread::launch ([safe, cancel, progress, asset]
        {
            const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("ultrapatcher-update");
            dir.createDirectory();
            const auto file = dir.getChildFile (asset.name);

            auto error = library::downloadAsset (asset, file, [cancel, progress] (double p) { progress->store (p); return ! cancel->load(); });

            juce::MessageManager::callAsync ([safe, error, file]
            {
                if (safe == nullptr)
                    return;

                safe->stopTimer();
                safe->progressBar.setVisible (false);
                safe->busy = false;
                safe->updateButtons();

                if (error.isNotEmpty())
                {
                    safe->setStatus (error);
                    return;
                }

                safe->finishInstall (file);
            });
        });
    }

    void finishInstall (const juce::File& file)
    {
        const auto appImage = juce::SystemStats::getEnvironmentVariable ("APPIMAGE", {});
        const bool standalone = juce::JUCEApplicationBase::isStandaloneApp();
        const auto plan = updater::planFor (updater::currentFlavour(), file, appImage, standalone);
        const auto error = updater::apply (plan, file, appImage);

        if (error.isNotEmpty())
        {
            setStatus (error);
            return;
        }

        setStatus ("The installer has started. " + plan.description);

        if (plan.closesApp && standalone)
            juce::Timer::callAfterDelay (800, [] { juce::JUCEApplicationBase::quit(); });
    }

    void timerCallback() override { progressValue = progressShared->load(); }

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (UpdateComponent)
};

class UpdateWindow final : public juce::DocumentWindow
{
public:
    UpdateWindow (UltrapatcherProcessor& p, std::function<void()> onClose)
        : juce::DocumentWindow ("Updates", theme::pal().face, juce::DocumentWindow::closeButton, false),
          onCloseFn (std::move (onClose))
    {
        setUsingNativeTitleBar (false);
        setTitleBarHeight (22);
        setContentOwned (new UpdateComponent (p), true);
        centreWithSize (getWidth(), getHeight());
        addToDesktop();
        setVisible (true);
    }

    void lookAndFeelChanged() override
    {
        juce::DocumentWindow::lookAndFeelChanged();
        setBackgroundColour (theme::pal().face);
    }

    void closeButtonPressed() override { if (onCloseFn) onCloseFn(); }

private:
    std::function<void()> onCloseFn;
};
}

std::unique_ptr<juce::DocumentWindow> openUpdateWindow (UltrapatcherProcessor& p, std::function<void()> onClose)
{
    return std::make_unique<UpdateWindow> (p, std::move (onClose));
}

void checkForUpdateAtStart (UltrapatcherProcessor& proc, std::function<void()> found)
{
    // One look per run, however many editors are opened.
    static std::atomic<bool> done { false };

    if (! proc.getCheckUpdates() || done.exchange (true))
        return;

    juce::WeakReference<UltrapatcherProcessor> weak (&proc);

    juce::Thread::launch ([weak, found = std::move (found)]
    {
        const auto info = updater::check (currentVersion());

        if (! info.ok || ! info.newer)
            return;

        juce::MessageManager::callAsync ([weak, found, info]
        {
            if (weak != nullptr && weak->getSkippedVersion() != info.tag)
                found();
        });
    });
}
