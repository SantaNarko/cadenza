#pragma once
// Updates from GitHub Releases: a check once a day and Help -> Check for Updates.
// Windows downloads the new installer, installs it quietly and opens Cadenza again;
// macOS and Linux open the download page. Only public release information is read.

#include <JuceHeader.h>

namespace CadenzaUpdate
{
    inline const char* repo = "Vakajank-cy/cadenza";

    inline bool newerThan (const String& a, const String& b)
    {
        auto pa = StringArray::fromTokens (a.trimCharactersAtStart ("v"), ".-", {});
        auto pb = StringArray::fromTokens (b.trimCharactersAtStart ("v"), ".-", {});
        for (int i = 0; i < 3; ++i)
        {
            const int x = pa[i].getIntValue(), y = pb[i].getIntValue();
            if (x != y)
                return x > y;
        }
        return false;
    }

    struct Info
    {
        bool ok = false, newer = false;
        String latest, notes, page, asset, error;
    };

    /** The "what's new" part of the release text, without the download table. */
    inline String notesOf (String body)
    {
        body = body.replace ("\r", "");
        StringArray out;
        for (auto& l : StringArray::fromLines (body))
        {
            auto t = l.trim();
            if (t.startsWithChar ('#') && (t.containsIgnoreCase ("download") || t.containsIgnoreCase ("files")))
                break;
            if (t.startsWithChar ('|'))
                continue;
            out.add (l.replace ("**", ""));
        }
        return out.joinIntoString ("\n").trim().substring (0, 700);
    }

    /** Asks GitHub (runs on a background thread). */
    inline Info fetch()
    {
        Info info;
        auto url = URL (String ("https://api.github.com/repos/") + repo + "/releases/latest");
        int status = 0;
        auto stream = url.createInputStream (URL::InputStreamOptions (URL::ParameterHandling::inAddress)
                                                 .withExtraHeaders ("Accept: application/vnd.github+json\r\nUser-Agent: Cadenza-updater")
                                                 .withConnectionTimeoutMs (15000)
                                                 .withStatusCode (&status));
        if (stream == nullptr || status != 200)
        {
            info.error = "GitHub: " + String (status);
            return info;
        }
        auto json = JSON::parse (stream->readEntireStreamAsString());
        info.latest = json["tag_name"].toString().trimCharactersAtStart ("v");
        info.page = json["html_url"].toString();
        info.notes = notesOf (json["body"].toString());
        info.newer = newerThan (info.latest, APP_VERSION);
        info.ok = info.latest.isNotEmpty();
       #if JUCE_WINDOWS
        if (auto* assets = json["assets"].getArray())
            for (auto& a : *assets)
            {
                auto name = a["name"].toString();
                if (name.startsWithIgnoreCase ("Cadenza-Setup-") && name.endsWithIgnoreCase (".exe"))
                    info.asset = a["browser_download_url"].toString();
            }
       #endif
        return info;
    }

    /** Downloads the installer, then runs it quietly once Cadenza has closed and opens Cadenza again. */
    class Installer : public ThreadWithProgressWindow
    {
    public:
        explicit Installer (Info i)
            : ThreadWithProgressWindow (TRANS ("Downloading the update..."), true, true), info (std::move (i)) {}

        void run() override
        {
            auto dir = File::getSpecialLocation (File::tempDirectory).getChildFile ("CadenzaUpdate");
            dir.createDirectory();
            setup = dir.getChildFile ("Cadenza-Setup.exe");
            setup.deleteFile();
            int status = 0;
            auto in = URL (info.asset).createInputStream (URL::InputStreamOptions (URL::ParameterHandling::inAddress)
                                                               .withExtraHeaders ("User-Agent: Cadenza-updater")
                                                               .withConnectionTimeoutMs (20000)
                                                               .withStatusCode (&status)
                                                               .withNumRedirectsToFollow (8));
            if (in == nullptr || status != 200)
            {
                error = TRANS ("Could not download the update.");
                return;
            }
            const auto total = in->getTotalLength();
            FileOutputStream out (setup);
            if (! out.openedOk())
            {
                error = TRANS ("Could not save the update.");
                return;
            }
            HeapBlock<char> buf (1 << 16);
            int64 got = 0;
            while (! in->isExhausted())
            {
                if (threadShouldExit())
                {
                    error = "cancelled";
                    return;
                }
                const int n = in->read (buf, 1 << 16);
                if (n <= 0)
                    break;
                out.write (buf, (size_t) n);
                got += n;
                if (total > 0)
                    setProgress ((double) got / (double) total);
            }
            out.flush();
            if (total > 0 && got != total)
                error = TRANS ("The download was not complete.");
        }

        void threadComplete (bool userPressedCancel) override
        {
            if (userPressedCancel || error == "cancelled")
                return;
            if (error.isNotEmpty())
            {
                AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Cadenza", error);
                return;
            }
           #if JUCE_WINDOWS
            // wait for Cadenza to close, install quietly into the same folder, open the new Cadenza
            auto me = File::getSpecialLocation (File::currentExecutableFile);
            auto cmd = setup.getSiblingFile ("update.cmd");
            cmd.replaceWithText ("@echo off\r\ntimeout /t 2 /nobreak >nul\r\n\"" + setup.getFullPathName()
                                 + "\" /VERYSILENT /SUPPRESSMSGBOXES /NORESTART\r\nstart \"\" \"" + me.getFullPathName() + "\"\r\n");
            cmd.startAsProcess();
            JUCEApplication::getInstance()->systemRequestedQuit();
           #endif
        }

        Info info;
        File setup;
        String error;
    };

    /** manual: from the Help menu (says "you have the newest" too). */
    inline void check (bool manual, PropertiesFile* props)
    {
        if (! manual && props != nullptr)
        {
            const auto last = props->getValue ("updateLastCheck").getLargeIntValue();
            if (Time::currentTimeMillis() - last < (int64) 20 * 3600 * 1000)
                return;
        }
        Thread::launch ([manual, props]
        {
            auto info = fetch();
            MessageManager::callAsync ([manual, props, info]
            {
                if (props != nullptr && info.ok)
                    props->setValue ("updateLastCheck", String (Time::currentTimeMillis()));
                if (! info.ok)
                {
                    if (manual)
                        AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Cadenza",
                                                          TRANS ("Could not check for updates.") + "\n" + info.error);
                    return;
                }
                if (! info.newer)
                {
                    if (manual)
                        AlertWindow::showMessageBoxAsync (MessageBoxIconType::InfoIcon, "Cadenza",
                                                          TRANS ("You have the newest version.") + " (" + String (APP_VERSION) + ")");
                    return;
                }
                if (! manual && props != nullptr && props->getValue ("updateSkip") == info.latest)
                    return;
                const bool canInstall = info.asset.isNotEmpty();
                auto text = TRANS ("You have") + " " + String (APP_VERSION) + "."
                          + (info.notes.isNotEmpty() ? "\n\n" + info.notes : String())
                          + (canInstall ? "\n\n" + TRANS ("The update downloads and installs by itself, then Cadenza opens again.") : String());
                auto* aw = new AlertWindow (TRANS ("Cadenza") + " " + info.latest + " " + TRANS ("is available"), text, MessageBoxIconType::InfoIcon);
                aw->addButton (canInstall ? TRANS ("Update now") : TRANS ("Download"), 1, KeyPress (KeyPress::returnKey));
                aw->addButton (TRANS ("Later"), 0, KeyPress (KeyPress::escapeKey));
                aw->addButton (TRANS ("Skip this version"), 2);
                aw->enterModalState (true, ModalCallbackFunction::create ([info, props, canInstall] (int r)
                {
                    if (r == 2 && props != nullptr)
                        props->setValue ("updateSkip", info.latest);
                    if (r != 1)
                        return;
                    if (! canInstall)
                    {
                        URL (info.page).launchInDefaultBrowser();
                        return;
                    }
                    (new Installer (info))->launchThread();
                }), true);
            });
        });
    }
}
