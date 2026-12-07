/*
    Fotosynth - a music-reactive visualizer plugin.
    Copyright (C) 2026 Eldrin. Licensed under GPLv3 or later.

    Presets: named looks. A preset holds the value of every look parameter
    (not the flash guard or the frame shape, which are session settings, and
    not window layout).
    Factory presets are built in; the user's own are small XML files in
    ~/Library/Application Support/Fotosynth/Presets. Use from the message
    thread only.
*/

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace fotosynth
{
    class PresetManager
    {
    public:
        explicit PresetManager(juce::AudioProcessorValueTreeState&);

        juce::StringArray factoryNames() const;
        /// The scene a built-in preset uses, or -1 if `name` is not one.
        int factoryScene(const juce::String& name) const;
        juce::StringArray userNames() const;
        bool isUserPreset(const juce::String& name) const;

        /// Favourites: presets the user has marked, built-in or their own.
        /// Kept in a small file beside the user's presets, so every session shares them.
        bool isFavourite(const juce::String& name) const;
        void setFavourite(const juce::String& name, bool shouldBeFavourite);
        juce::StringArray favouriteNames() const;

        /// Sets the look parameters from the named preset. False if it does not exist or cannot be read.
        bool load(const juce::String& name);

        /// Saves the current look under `name`, replacing a user preset of that name.
        /// Fails for an empty name or the name of a factory preset.
        bool save(const juce::String& name, juce::String& error);

        bool remove(const juce::String& name);

        /// A fresh scene, palette and settings, chosen to be worth looking at:
        /// brightness stays near the middle and long trails are uncommon.
        /// With `keepScene`, the scene stays as it is and everything else is new.
        void randomize(bool keepScene = false);

        /// The scene a preset uses, built-in or the user's; -1 if it cannot be read.
        int sceneOf(const juce::String& name) const;

        /// Every preset, built-in first, then the user's.
        juce::StringArray allNames() const;

        /// Loads the preset after the current one, wrapping round.
        /// With a scene given, only that scene's presets are stepped through;
        /// if it has no other preset, the look is randomized within the scene instead.
        void loadNext(int onlyScene = -1);
        void loadPrevious();

        /// Loads a preset at random, playing each once before any repeats.
        void loadShuffled(int onlyScene = -1);

        /// Returns to the look before the last load or randomize. Calling it
        /// again swaps back, so it also works as an A/B switch.
        bool canGoBack() const { return ! previousValues.empty(); }
        void goBack();

        /// The preset last loaded or saved; empty if none.
        juce::String currentName() const { return current; }
        void setCurrentName(const juce::String& name) { current = name; }

        /// True when a parameter has moved since the current preset was loaded.
        bool isModified() const;

        static juce::File directory();

    private:
        void loadFavourites() const;
        mutable juce::StringArray favourites;
        mutable bool favouritesLoaded = false;
        using Values = std::map<juce::String, float>;

        Values captureValues() const;
        void applyValues(const Values&);
        void rememberCurrentLook();
        juce::File fileFor(const juce::String& name) const;
        static juce::String cleanName(const juce::String& name);
        static bool isLookParameter(const juce::String& id);

        juce::AudioProcessorValueTreeState& parameters;
        juce::String current;
        Values loadedValues;
        Values previousValues;
        juce::String previousName;
        juce::Random random;
        juce::StringArray shuffleBag;
        int shuffleScene = -1; ///< the scene the bag was filled for, or -1 for all
    };
}
