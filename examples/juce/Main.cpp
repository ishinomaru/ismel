#include <BinaryData.h>
#include <ismel/transpose.h>
#include <juce_gui_extra/juce_gui_extra.h>

#include <exception>
#include <initializer_list>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "PlayedMeasures.h"
#include "ScoreViewport.h"

namespace {

constexpr int kMostSemitones = 12;

/// The MusicXML in a file. An .mxl is a zip that says where in it that is.
juce::MemoryBlock readMusicXml(const juce::File& file) {
  juce::MemoryBlock data;
  if (!file.hasFileExtension("mxl")) {
    file.loadFileAsData(data);
    return data;
  }
  juce::ZipFile zip(file);
  const auto open = [&zip](const juce::String& name) {
    return std::unique_ptr<juce::InputStream>(
        zip.createStreamForEntry(zip.getIndexOfFileName(name)));
  };
  const auto container = open("META-INF/container.xml");
  if (!container) return data;
  const auto xml = juce::parseXML(container->readEntireStreamAsString());
  const auto* roots = xml ? xml->getChildByName("rootfiles") : nullptr;
  const auto* root = roots ? roots->getChildByName("rootfile") : nullptr;
  if (!root) return data;
  if (const auto stream = open(root->getStringAttribute("full-path"))) {
    stream->readIntoMemoryBlock(data);
  }
  return data;
}

class MainComponent : public juce::Component, private juce::Timer {
 public:
  MainComponent()
      : view_(juce::Typeface::createSystemTypefaceFor(
            BinaryData::Bravura_otf, BinaryData::Bravura_otfSize)) {
    open_.onClick = [this] { chooseFile(); };
    play_.onClick = [this] { isTimerRunning() ? stop() : play(); };
    smaller_.onClick = [this] { zoom(1 / 1.2f); };
    larger_.onClick = [this] { zoom(1.2f); };
    smaller_.setTitle("Smaller");
    larger_.setTitle("Larger");

    transpose_.setTitle("Transpose");
    for (int by = kMostSemitones; by >= -kMostSemitones; --by) {
      transpose_.addItem(by == 0 ? juce::String("Original key")
                                 : (by > 0 ? "+" : "") + juce::String(by),
                         transpose_.getNumItems() + 1);
    }
    transpose_.setSelectedItemIndex(kMostSemitones, juce::dontSendNotification);
    transpose_.onChange = [this] { show(); };

    view_.score().onClick = [this](ismel::NoteId note) { pick(note); };

    for (juce::Component* child : std::initializer_list<juce::Component*>{
             &open_, &play_, &transpose_, &smaller_, &larger_, &view_}) {
      addAndMakeVisible(child);
    }
    setSize(1000, 720);
    load(BinaryData::auld_lang_syne_musicxml,
         static_cast<size_t>(BinaryData::auld_lang_syne_musicxmlSize));
  }

  void open(const juce::File& file) {
    const auto data = readMusicXml(file);
    load(data.getData(), data.getSize());
  }

  void resized() override {
    auto area = getLocalBounds();
    auto bar = area.removeFromTop(44).reduced(6);
    const auto place = [&bar](juce::Component& child, int width) {
      child.setBounds(bar.removeFromLeft(width));
      bar.removeFromLeft(6);
    };
    place(open_, 90);
    place(play_, 90);
    place(transpose_, 130);
    place(smaller_, 36);
    place(larger_, 36);
    view_.setBounds(area);
  }

 private:
  void chooseFile() {
    chooser_ = std::make_unique<juce::FileChooser>(
        "Open a score", juce::File(), "*.musicxml;*.xml;*.mxl");
    chooser_->launchAsync(juce::FileBrowserComponent::openMode |
                              juce::FileBrowserComponent::canSelectFiles,
                          [this](const juce::FileChooser& chooser) {
                            const auto file = chooser.getResult();
                            if (file != juce::File()) open(file);
                          });
  }

  void load(const void* data, size_t size) {
    std::string error;
    try {
      auto score =
          ismel::Score::parse({static_cast<const char*>(data), size}, &error);
      if (score) {
        // Laid out first, as that throws for a score that is too large.
        view_.setScore(ismel::transposed(*score, transposition()));
        playback_ = ismel::playbackOf(*score);
        played_.emplace(*score, playback_);
        score_ = std::move(score);
        stop();
        quarters_ = 0;
        view_.score().select(ismel::kNoNote);
        view_.setCursor(std::nullopt);
        view_.setViewPosition(0, 0);
        return;
      }
    } catch (const std::exception& e) {
      error = e.what();
    }
    juce::NativeMessageBox::showMessageBoxAsync(
        juce::MessageBoxIconType::WarningIcon, "This score cannot be opened",
        error);
  }

  ismel::Transposition transposition() const {
    ismel::Transposition by;
    by.semitones = kMostSemitones - transpose_.getSelectedItemIndex();
    return by;
  }

  /// The view has a transposed copy, whose notes have the same ids.
  void show() {
    if (score_) view_.setScore(ismel::transposed(*score_, transposition()));
  }

  void zoom(float by) {
    view_.setStaffSpace(
        juce::jlimit(4.0f, 24.0f, view_.score().staffSpace() * by));
  }

  void pick(ismel::NoteId id) {
    view_.score().select(id);
    if (id == ismel::kNoNote) return;
    const auto& note = score_->notes()[static_cast<size_t>(id)];
    moveTo(played_->quartersAt({note.measure, note.onset.toDouble()}));
  }

  // There is no sound here: a timer stands in for the transport of a host or a
  // player of your own.

  void play() {
    if (!played_) return;
    if (quarters_ >= played_->length()) quarters_ = 0;
    view_.score().select(ismel::kNoNote);
    last_ = juce::Time::getMillisecondCounterHiRes();
    startTimerHz(60);
    play_.setButtonText("Stop");
  }

  void stop() {
    stopTimer();
    play_.setButtonText("Play");
  }

  void timerCallback() override {
    const double now = juce::Time::getMillisecondCounterHiRes();
    moveTo(quarters_ + (now - last_) / 60000 * tempo());
    last_ = now;
    if (quarters_ >= played_->length()) {
      stop();
      view_.setCursor(std::nullopt);
    }
  }

  /// Of the last mark before the cursor, in quarter notes a minute.
  double tempo() const {
    const auto now = played_->timeAt(quarters_);
    double bpm = 120;
    for (const auto& tempo : playback_.tempos) {
      const auto measure = static_cast<int>(tempo.measure);
      if (measure > now.measure ||
          (measure == now.measure && tempo.at.toDouble() > now.at)) {
        break;
      }
      bpm = tempo.bpm;
    }
    return bpm;
  }

  void moveTo(double quarters) {
    quarters_ = quarters;
    view_.setCursor(played_->timeAt(quarters));
  }

  std::optional<ismel::Score> score_;
  ismel::Playback playback_;
  std::optional<PlayedMeasures> played_;
  double quarters_ = 0;
  double last_ = 0;  // When the timer was last here, in milliseconds.

  juce::TextButton open_{"Open..."}, play_{"Play"}, smaller_{"-"}, larger_{"+"};
  juce::ComboBox transpose_;
  ScoreViewport view_;
  std::unique_ptr<juce::FileChooser> chooser_;
};

class ExampleApplication : public juce::JUCEApplication {
 public:
  const juce::String getApplicationName() override {
    return JUCE_APPLICATION_NAME_STRING;
  }
  const juce::String getApplicationVersion() override {
    return JUCE_APPLICATION_VERSION_STRING;
  }

  void initialise(const juce::String&) override {
    window_ = std::make_unique<Window>(getApplicationName());
    const auto arguments = getCommandLineParameterArray();
    if (!arguments.isEmpty()) {
      window_->content().open(juce::File::getCurrentWorkingDirectory()
                                  .getChildFile(arguments[0].unquoted()));
    }
  }

  void shutdown() override { window_.reset(); }

 private:
  class Window : public juce::DocumentWindow {
   public:
    explicit Window(const juce::String& name)
        : DocumentWindow(
              name,
              juce::LookAndFeel::getDefaultLookAndFeel().findColour(
                  backgroundColourId),
              allButtons) {
      setUsingNativeTitleBar(true);
      setContentOwned(new MainComponent, true);
      setResizable(true, false);
      setResizeLimits(480, 320, 10000, 10000);
      centreWithSize(getWidth(), getHeight());
      setVisible(true);
    }

    MainComponent& content() {
      return *static_cast<MainComponent*>(getContentComponent());
    }

    void closeButtonPressed() override { quit(); }
  };

  std::unique_ptr<Window> window_;
};

}  // namespace

START_JUCE_APPLICATION(ExampleApplication)
