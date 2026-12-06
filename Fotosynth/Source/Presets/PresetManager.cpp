/*
    Fotosynth - a music-reactive visualizer plugin.
    Copyright (C) 2026 Eldrin. Licensed under GPLv3 or later.
*/

#include "PresetManager.h"
#include "../Parameters.h"

namespace fotosynth
{
    namespace
    {
        // Values are the parameters' real values: 0..1 for the sliders, a
        // whole number for Symmetry, and an index for Scene and Palette.
        struct FactoryPreset
        {
            const char* name;
            int scene, palette, symmetry;
            float react, chaos, trails, heat, brightness, vignette;
        };

        const FactoryPreset factoryPresets[] = {
            //  name               scene palette sym  react chaos trails heat  bright vignette
            { "Lagoon Drift",        0,    0,     0,  0.50f, 0.50f, 0.30f, 0.50f, 0.50f, 0.30f },
            { "Voltage Mandala",     0,    7,    12,  1.00f, 1.00f, 0.00f, 0.00f, 0.50f, 0.00f },
            { "Ember Bloom",         0,    1,     6,  0.70f, 0.65f, 0.55f, 0.75f, 0.50f, 0.35f },
            { "Glass Cathedral",     1,    4,     0,  0.60f, 0.50f, 0.20f, 0.45f, 0.55f, 0.40f },
            { "Borealis Vault",      1,    2,     6,  0.70f, 0.40f, 0.35f, 0.60f, 0.50f, 0.30f },
            { "Night Transit",       2,    0,     0,  0.80f, 0.35f, 0.15f, 0.55f, 0.50f, 0.25f },
            { "Neon Aperture",       2,    7,     8,  0.90f, 0.60f, 0.40f, 0.65f, 0.50f, 0.20f },
            { "Lantern Plate",       3,    5,     0,  0.70f, 0.20f, 0.10f, 0.40f, 0.55f, 0.35f },
            { "Frost Lattice",       3,    4,     4,  0.80f, 0.30f, 0.45f, 0.60f, 0.50f, 0.20f },
            { "Graphite Study",      1,    6,     2,  0.50f, 0.55f, 0.00f, 0.25f, 0.55f, 0.45f },
            { "Lagoon Analyser",     4,    0,     0,  0.60f, 0.00f, 0.10f, 0.40f, 0.50f, 0.20f },
            { "Voltage Bars",        4,    7,     0,  0.80f, 0.70f, 0.25f, 0.55f, 0.50f, 0.20f },
            { "Ember Swarm",         5,    1,     0,  0.80f, 0.20f, 0.25f, 0.50f, 0.50f, 0.30f },
            { "Borealis Bloom",      5,    2,     6,  0.90f, 0.35f, 0.45f, 0.60f, 0.50f, 0.20f },
            { "Northern Curtain",    6,    2,     0,  0.70f, 0.45f, 0.30f, 0.50f, 0.50f, 0.25f },
            { "Rose Window",         7,    3,     8,  0.80f, 0.35f, 0.15f, 0.45f, 0.50f, 0.30f },
            { "Lagoon Glass",        7,    0,     0,  0.70f, 0.20f, 0.10f, 0.40f, 0.50f, 0.25f },
            { "Lantern Dunes",       8,    5,     0,  0.80f, 0.40f, 0.00f, 0.50f, 0.50f, 0.30f },
            { "Frost Ridge",         8,    4,     1,  0.80f, 0.70f, 0.10f, 0.45f, 0.50f, 0.25f },
            { "Dusk Corolla",        9,    3,     0,  0.80f, 0.50f, 0.35f, 0.55f, 0.50f, 0.25f },
            { "Kiln Molten",        10,    1,     0,  0.80f, 0.40f, 0.20f, 0.50f, 0.50f, 0.30f },
            { "Voltage Slick",      11,    7,     0,  0.80f, 0.35f, 0.10f, 0.45f, 0.50f, 0.20f },
            { "Dusk Marbling",      11,    3,     2,  0.70f, 0.60f, 0.30f, 0.55f, 0.50f, 0.30f },
            { "Dusk Vortex",        12,    3,     0,  0.85f, 0.35f, 0.15f, 0.50f, 0.50f, 0.25f },
            { "Kiln Bloom",         12,    1,     6,  0.80f, 0.20f, 0.30f, 0.60f, 0.50f, 0.20f },
            { "Graphite Warp",      13,    6,     0,  0.85f, 0.55f, 0.00f, 0.25f, 0.50f, 0.20f },
            { "Lantern Hive",       14,    5,     0,  0.85f, 0.45f, 0.15f, 0.50f, 0.50f, 0.30f },
            { "Borealis Labyrinth", 15,    2,     0,  0.80f, 0.40f, 0.30f, 0.55f, 0.50f, 0.25f },
            { "Dusk Horizon",       16,    3,     0,  0.85f, 0.50f, 0.00f, 0.50f, 0.50f, 0.20f },
            { "Lagoon Horizon",     16,    0,     0,  0.80f, 0.85f, 0.00f, 0.45f, 0.50f, 0.25f },
            { "Seahorse Valley",    17,    0,     0,  0.70f, 0.45f, 0.00f, 0.45f, 0.50f, 0.20f },
            { "Voltage Mandelbrot", 17,    7,     0,  0.80f, 0.75f, 0.10f, 0.50f, 0.50f, 0.20f },
            { "Dusk Julia",         18,    3,     0,  0.85f, 0.40f, 0.10f, 0.50f, 0.50f, 0.25f },
            { "Julia Mandala",      18,    2,     6,  0.80f, 0.55f, 0.20f, 0.55f, 0.50f, 0.20f },
            { "Kiln Ship",          19,    1,     0,  0.75f, 0.50f, 0.00f, 0.50f, 0.50f, 0.25f },
            { "Voltage Newton",     20,    7,     0,  0.85f, 0.50f, 0.05f, 0.45f, 0.50f, 0.20f },
            { "Borealis Magnet",    21,    2,     0,  0.80f, 0.50f, 0.05f, 0.45f, 0.50f, 0.25f },
            { "Lantern Multibrot",  22,    5,     0,  0.80f, 0.45f, 0.10f, 0.50f, 0.50f, 0.25f },
            { "Dusk Mandelbulb",    23,    3,     0,  0.80f, 0.50f, 0.00f, 0.45f, 0.50f, 0.30f },
            { "Frost Mandelbox",    24,    4,     0,  0.80f, 0.50f, 0.00f, 0.45f, 0.55f, 0.30f },
            { "Kiln Sponge",        25,    1,     0,  0.85f, 0.50f, 0.00f, 0.50f, 0.50f, 0.25f },
            { "Borealis Pyramid",   26,    2,     0,  0.80f, 0.60f, 0.10f, 0.50f, 0.50f, 0.30f },
            { "Lagoon Gates",       27,    0,     0,  0.85f, 0.45f, 0.00f, 0.45f, 0.50f, 0.25f },
            { "Lantern Gallery",    28,    5,     0,  0.80f, 0.50f, 0.00f, 0.40f, 0.50f, 0.25f },
            { "Circle Limit",       29,    0,     0,  0.80f, 0.25f, 0.00f, 0.40f, 0.50f, 0.20f },
            { "Voltage Limit",      29,    7,     0,  0.85f, 0.80f, 0.10f, 0.50f, 0.50f, 0.20f },
            { "Graphite Metamorphosis", 30, 6,    0,  0.80f, 0.35f, 0.00f, 0.25f, 0.50f, 0.20f },
            { "Golden Web",         31,    5,     0,  0.85f, 0.25f, 0.30f, 0.65f, 0.50f, 0.20f },
            { "Violet Tide",        31,    3,     0,  0.85f, 0.35f, 0.35f, 0.65f, 0.50f, 0.20f },
            { "Spiral Drift",       32,    3,     0,  0.85f, 0.55f, 0.30f, 0.60f, 0.50f, 0.20f },
            { "Voltage Galaxy",     32,    7,     0,  0.85f, 0.90f, 0.35f, 0.60f, 0.50f, 0.20f },
            { "Bullseye Bloom",     33,    7,     0,  0.85f, 0.45f, 0.00f, 0.40f, 0.50f, 0.15f },
            { "Lantern Bullseye",   33,    5,     0,  0.85f, 0.15f, 0.00f, 0.40f, 0.50f, 0.20f },
            { "Whirlpool Eyes",     34,    3,     0,  0.85f, 0.45f, 0.00f, 0.40f, 0.50f, 0.15f },
            { "Dragon Scales",      35,    1,     0,  0.85f, 0.50f, 0.00f, 0.40f, 0.50f, 0.15f },
            { "Serpent Coil",       36,    2,     0,  0.85f, 0.40f, 0.00f, 0.40f, 0.50f, 0.15f },
            { "Lagoon Romanesco",   37,    0,     0,  0.85f, 0.50f, 0.00f, 0.40f, 0.50f, 0.15f },
            { "Flower of Life",     38,    5,     0,  0.80f, 0.40f, 0.10f, 0.55f, 0.50f, 0.25f },
            { "Into the Light",     39,    1,     0,  0.80f, 0.45f, 0.10f, 0.55f, 0.50f, 0.20f },
            { "Hall of Light",      40,    3,     0,  0.85f, 0.45f, 0.00f, 0.55f, 0.50f, 0.20f },
            { "Frost Moire",        41,    4,     0,  0.80f, 0.40f, 0.00f, 0.30f, 0.50f, 0.20f },
            { "Slit-Scan Gate",     42,    7,     0,  0.85f, 0.50f, 0.10f, 0.50f, 0.50f, 0.20f },
            { "Lantern Wormhole",   43,    5,     0,  0.85f, 0.45f, 0.15f, 0.55f, 0.50f, 0.20f },
            { "Prism Gates",        44,    2,     0,  0.85f, 0.60f, 0.20f, 0.60f, 0.50f, 0.20f },
            { "Jack Lattice",       45,    4,     0,  0.85f, 0.50f, 0.00f, 0.45f, 0.55f, 0.25f },
            { "Cantor Dust",        46,    1,     0,  0.85f, 0.50f, 0.00f, 0.45f, 0.55f, 0.25f },
            { "Voltage Spirograph", 47,    7,     0,  0.85f, 0.45f, 0.45f, 0.60f, 0.50f, 0.20f },
            { "Starfield",          48,    6,     0,  0.80f, 0.30f, 0.20f, 0.50f, 0.50f, 0.15f },
        };

        const FactoryPreset* findFactory(const juce::String& name)
        {
            for (const auto& preset : factoryPresets)
                if (name == preset.name)
                    return &preset;
            return nullptr;
        }
    }

    PresetManager::PresetManager(juce::AudioProcessorValueTreeState& p) : parameters(p) {}

    juce::File PresetManager::directory()
    {
        auto base = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
       #if JUCE_MAC
        base = base.getChildFile("Application Support");
       #endif
        return base.getChildFile("Fotosynth").getChildFile("Presets");
    }

    juce::String PresetManager::cleanName(const juce::String& name)
    {
        return juce::File::createLegalFileName(name.trim()).substring(0, 60).trim();
    }

    juce::File PresetManager::fileFor(const juce::String& name) const
    {
        return directory().getChildFile(cleanName(name) + ".fotosynth");
    }

    bool PresetManager::isLookParameter(const juce::String& id)
    {
        // The flash guard and the frame shape are session settings, not part of a look.
        return id != ParamID::flashGuard && id != ParamID::frame;
    }

    juce::StringArray PresetManager::factoryNames() const
    {
        juce::StringArray names;
        for (const auto& preset : factoryPresets)
            names.add(preset.name);
        return names;
    }

    int PresetManager::factoryScene(const juce::String& name) const
    {
        const auto* factory = findFactory(name);
        return factory != nullptr ? factory->scene : -1;
    }

    juce::StringArray PresetManager::userNames() const
    {
        juce::StringArray names;
        for (const auto& file : directory().findChildFiles(juce::File::findFiles, false, "*.fotosynth"))
            names.add(file.getFileNameWithoutExtension());
        names.sortNatural();
        return names;
    }

    bool PresetManager::isUserPreset(const juce::String& name) const
    {
        return name.isNotEmpty() && findFactory(name) == nullptr && fileFor(name).existsAsFile();
    }

    PresetManager::Values PresetManager::captureValues() const
    {
        Values values;
        for (auto* parameter : parameters.processor.getParameters())
            if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*>(parameter))
                if (isLookParameter(ranged->getParameterID()))
                    values[ranged->getParameterID()] = ranged->convertFrom0to1(ranged->getValue());
        return values;
    }

    void PresetManager::applyValues(const Values& values)
    {
        for (const auto& [id, value] : values)
        {
            if (! isLookParameter(id))
                continue;
            if (auto* parameter = parameters.getParameter(id))
            {
                const float normalised = parameter->convertTo0to1(parameter->getNormalisableRange().snapToLegalValue(value));
                parameter->beginChangeGesture();
                parameter->setValueNotifyingHost(normalised);
                parameter->endChangeGesture();
            }
        }
        loadedValues = captureValues();
    }

    bool PresetManager::load(const juce::String& name)
    {
        Values values;

        if (const auto* factory = findFactory(name))
        {
            values[ParamID::scene] = (float) factory->scene;
            values[ParamID::palette] = (float) factory->palette;
            values[ParamID::symmetry] = (float) factory->symmetry;
            values[ParamID::react] = factory->react;
            values[ParamID::chaos] = factory->chaos;
            values[ParamID::trails] = factory->trails;
            values[ParamID::heat] = factory->heat;
            values[ParamID::brightness] = factory->brightness;
            values[ParamID::vignette] = factory->vignette;
        }
        else
        {
            const auto xml = juce::parseXML(fileFor(name));
            if (xml == nullptr || ! xml->hasTagName("FotosynthPreset"))
                return false;
            for (auto* entry : xml->getChildWithTagNameIterator("Parameter"))
                values[entry->getStringAttribute("id")] = (float) entry->getDoubleAttribute("value");
            if (values.empty())
                return false;
        }

        rememberCurrentLook();
        applyValues(values);
        current = name;
        return true;
    }

    void PresetManager::rememberCurrentLook()
    {
        previousValues = captureValues();
        previousName = current;
    }

    void PresetManager::randomize()
    {
        rememberCurrentLook();

        const auto choiceCount = [this](const char* id)
        {
            auto* choice = dynamic_cast<juce::AudioParameterChoice*>(parameters.getParameter(id));
            return choice != nullptr ? choice->choices.size() : 1;
        };
        const auto between = [this](float low, float high) { return low + (high - low) * random.nextFloat(); };

        // Symmetry is off a little under half the time; otherwise one of the
        // counts that look best.
        static const int symmetries[] = { 1, 2, 3, 4, 5, 6, 8, 10, 12 };
        const int symmetry = random.nextFloat() < 0.45f ? 0 : symmetries[random.nextInt((int) std::size(symmetries))];

        const float trails = random.nextFloat();

        Values values;
        values[ParamID::scene] = (float) random.nextInt(choiceCount(ParamID::scene));
        values[ParamID::palette] = (float) random.nextInt(choiceCount(ParamID::palette));
        values[ParamID::symmetry] = (float) symmetry;
        values[ParamID::react] = between(0.45f, 1.0f);
        values[ParamID::chaos] = between(0.0f, 1.0f);
        values[ParamID::trails] = 0.85f * trails * trails;
        values[ParamID::heat] = between(0.15f, 0.85f);
        values[ParamID::brightness] = between(0.45f, 0.60f);
        values[ParamID::vignette] = between(0.0f, 0.5f);

        applyValues(values);
        current = "Randomized";
    }

    juce::StringArray PresetManager::allNames() const
    {
        auto names = factoryNames();
        names.addArray(userNames());
        return names;
    }

    void PresetManager::loadNext()
    {
        const auto names = allNames();
        if (names.isEmpty())
            return;
        const int index = names.indexOf(current);
        load(names[(index + 1) % names.size()]);
    }

    void PresetManager::loadPrevious()
    {
        const auto names = allNames();
        if (names.isEmpty())
            return;
        const int index = names.indexOf(current);
        load(names[index <= 0 ? names.size() - 1 : index - 1]);
    }

    void PresetManager::loadShuffled()
    {
        // Refill the bag when it runs out, leaving out the look now showing
        // so the same one never plays twice running.
        shuffleBag.removeString(current);
        if (shuffleBag.isEmpty())
        {
            shuffleBag = allNames();
            shuffleBag.removeString(current);
        }
        if (shuffleBag.isEmpty())
            return;
        const int pick = random.nextInt(shuffleBag.size());
        const auto name = shuffleBag[pick];
        shuffleBag.remove(pick);
        load(name);
    }

    void PresetManager::goBack()
    {
        if (previousValues.empty())
            return;
        const auto values = previousValues;
        const auto name = previousName;
        rememberCurrentLook();
        applyValues(values);
        current = name;
    }

    bool PresetManager::save(const juce::String& requestedName, juce::String& error)
    {
        const auto name = cleanName(requestedName);
        if (name.isEmpty())
        {
            error = "Give the preset a name.";
            return false;
        }
        if (findFactory(name) != nullptr)
        {
            error = "That is a built-in preset's name. Choose another.";
            return false;
        }

        juce::XmlElement xml("FotosynthPreset");
        xml.setAttribute("version", 1);
        const auto values = captureValues();
        for (const auto& [id, value] : values)
        {
            auto* entry = xml.createNewChildElement("Parameter");
            entry->setAttribute("id", id);
            entry->setAttribute("value", (double) value);
        }

        const auto folder = directory();
        if (! folder.createDirectory().wasOk() || ! xml.writeTo(fileFor(name)))
        {
            error = "Could not write to " + folder.getFullPathName();
            return false;
        }

        loadedValues = values;
        current = name;
        return true;
    }

    bool PresetManager::remove(const juce::String& name)
    {
        if (! isUserPreset(name) || ! fileFor(name).deleteFile())
            return false;
        if (current == name)
            current.clear();
        return true;
    }

    bool PresetManager::isModified() const
    {
        if (current.isEmpty() || loadedValues.empty())
            return false;
        const auto now = captureValues();
        for (const auto& [id, value] : loadedValues)
        {
            const auto found = now.find(id);
            if (found != now.end() && std::abs(found->second - value) > 1.0e-4f)
                return true;
        }
        return false;
    }
}
