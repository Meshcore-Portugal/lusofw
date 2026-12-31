#include <gtest/gtest.h>

#include <cstdio>
#include <cstring>
#include <string>

#include "../../src/helpers/CompanionNodePrefs.h"

class ReplayStream : public Stream {
  const char* _text;
  int _pos = 0;
  int _len;

public:
  explicit ReplayStream(const char* text) : _text(text), _len(strlen(text)) { }

  int available() override { return _len - _pos; }
  int read() override { return _pos < _len ? _text[_pos++] : -1; }
  int peek() override { return _pos < _len ? _text[_pos] : -1; }
};

class CaptureStream : public Stream {
  std::string _text;

  size_t emit(long long value) {
    char text[24];
    int length = snprintf(text, sizeof(text), "%lld", value);
    return write(reinterpret_cast<const uint8_t*>(text), length);
  }

public:
  size_t write(uint8_t value) override {
    _text.push_back(static_cast<char>(value));
    return 1;
  }

  size_t write(const uint8_t* buffer, size_t size) override {
    _text.append(reinterpret_cast<const char*>(buffer), size);
    return size;
  }

  size_t print(unsigned char value, int = DEC) override { return emit(value); }
  size_t print(int value, int = DEC) override { return emit(value); }
  size_t print(unsigned int value, int = DEC) override { return emit(value); }
  size_t print(long value, int = DEC) override { return emit(value); }
  size_t print(unsigned long value, int = DEC) override { return emit(value); }
  size_t print(long long value, int = DEC) override { return emit(value); }
  size_t print(unsigned long long value, int = DEC) override { return emit(value); }

  const std::string& text() const { return _text; }
};

#if 0
// Re-enable test once we can SET fem_ values in companion
TEST(CompanionNodePrefs, RxGainSettingsRoundTripIndependently) {
  NodePrefs saved;
  saved.rx_boosted_gain = 0;
  saved.radio_fem_rxgain = 1;
  saved.radio_fem_txgain = 0;

  CaptureStream output;
  ASSERT_TRUE(saved.saveSerial(output));
  EXPECT_NE(std::string::npos, output.text().find("rxgain:0"));
  EXPECT_NE(std::string::npos, output.text().find("fem_rxgain:1"));
  EXPECT_NE(std::string::npos, output.text().find("fem_txgain:0"));

  ReplayStream input("{radio:{rxgain:1,fem_rxgain:0,fem_txgain:1}}");
  NodePrefs loaded;
  loaded.rx_boosted_gain = 0;
  loaded.radio_fem_rxgain = 1;
  loaded.radio_fem_txgain = 0;

  ASSERT_TRUE(loaded.loadSerial(input));
  EXPECT_EQ(1, loaded.rx_boosted_gain);
  EXPECT_EQ(0, loaded.radio_fem_rxgain);
  EXPECT_EQ(1, loaded.radio_fem_txgain);
}

TEST(CompanionNodePrefs, InterferenceThresholdRoundTrip) {
  NodePrefs saved;
  saved.interference_threshold = 14;

  CaptureStream output;
  ASSERT_TRUE(saved.saveSerial(output));
  EXPECT_NE(std::string::npos, output.text().find("int_thr:14"));

  ReplayStream input("{radio:{int_thr:16}}");
  NodePrefs loaded;
  loaded.interference_threshold = 0;

  ASSERT_TRUE(loaded.loadSerial(input));
  EXPECT_EQ(16, loaded.interference_threshold);
}

TEST(CompanionNodePrefs, MissingInterferenceThresholdKeepsDefault) {
  ReplayStream input("{radio:{sf:8}}");
  NodePrefs loaded;

  ASSERT_TRUE(loaded.loadSerial(input));
#if defined(LUSOFW_RADIO_AUTO_THRESH)
  EXPECT_EQ(255, loaded.interference_threshold);
#else
  EXPECT_EQ(0, loaded.interference_threshold);
#endif
}
#endif

// Loads prefs the way DataStore::loadPrefs does: a file without the flag counts as 0.
static bool loadAndMigrate(NodePrefs& prefs, const char* text) {
  ReplayStream input(text);
  prefs.int_thr_mig = 0;
  EXPECT_TRUE(prefs.loadSerial(input));
  return prefs.migrateRadioDefaults();
}

TEST(CompanionNodePrefs, RadioDefaultsMigrateOnce) {
  for (const char* text : {"{radio:{cad:1,int_thr:14,agc_int:1,hash_mode:0}}",                   // before the flag
                           "{radio:{cad:1,int_thr:0,agc_int:1,hash_mode:2},int_thr_mig:1}"}) {   // older migration done
    NodePrefs prefs;
    EXPECT_TRUE(loadAndMigrate(prefs, text));
    EXPECT_EQ(1, prefs.path_hash_mode);
    EXPECT_EQ(0, prefs.cad_enabled);
#if defined(LUSOFW_RADIO_AUTO_THRESH)
    EXPECT_EQ(255, prefs.interference_threshold);
#endif
#if defined(USE_SX1262)
    EXPECT_EQ(0, prefs.agc_reset_interval);
#else
    EXPECT_EQ(1, prefs.agc_reset_interval);   // other radios keep the saved value
#endif

    // Values set after the migration survive a reboot.
    prefs.path_hash_mode = 2;
    prefs.cad_enabled = 1;
    prefs.interference_threshold = 0;
    prefs.agc_reset_interval = 2;
    CaptureStream output;
    ASSERT_TRUE(prefs.saveSerial(output));
    NodePrefs again;
    EXPECT_FALSE(loadAndMigrate(again, output.text().c_str()));
    EXPECT_EQ(2, again.path_hash_mode);
    EXPECT_EQ(1, again.cad_enabled);
    EXPECT_EQ(0, again.interference_threshold);
    EXPECT_EQ(2, again.agc_reset_interval);
  }
}

int main(int argc, char** argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
