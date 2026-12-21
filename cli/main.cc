/*
chattergram-cli: encode/decode WAV files, or send/listen on audio devices
*/

#include <atomic>
#include <chrono>
#include <cerrno>
#include <cctype>
#include <csignal>
#include <ctime>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>

#include "chattergram_version.h"
#include "adif.hh"
#include "audio_engine.hh"
#include "modem.hh"
#include "ptt.hh"
#include "wav.hh"

using namespace chattergram;

namespace {

const char *usage =
	"usage:\n"
	"  chattergram-cli encode [tx options] [-o FILE] [MESSAGE]\n"
	"  chattergram-cli send   [tx options] [-d DEVICE] [MESSAGE]\n"
	"      MESSAGE      UTF-8 text, at most 170 bytes; omit for a ping, '-' reads stdin\n"
	"      -i FILE      read the message from a UTF-8 text file instead ('-' for stdin)\n"
	"      -o FILE      output WAV (default: chattergram.wav, '-' for stdout)\n"
	"      -c CALL      your call sign, A-Z 0-9, e.g. W1AW or W1AW/P (required);\n"
	"                   the header carries the base call (W1AW)\n"
	"      -r RATE      8000, 16000, 32000, 44100 or 48000\n"
	"                   (default: 8000 for encode, 48000 for send)\n"
	"      -f HZ        carrier frequency (default: 1500)\n"
	"      -n SYMBOLS   leading noise symbols: 0 1 3 6 11 22 (default: 6)\n"
	"      -C CHANNEL   mono, left, right or analytic (default: mono)\n"
	"      --fancy      append the call sign as a visual spectrogram header\n"
	"      --ptt METHOD key the radio (send only): rts, dtr or cm108 (default: none, use VOX)\n"
	"      --ptt-port PORT  serial port, or CM108 device from 'devices' (cm108 default: first found)\n"
	"      --ptt-gpio N     CM108 GPIO pin, 1-8 (default: 3)\n"
	"      --ptt-delay MS   key-up delay before the audio (default: 200)\n"
	"      --ptt-tail MS    keep keyed after the audio (default: 100)\n"
	"\n"
	"  chattergram-cli decode [rx options] FILE\n"
	"  chattergram-cli listen [rx options] [-d DEVICE] [-r RATE]\n"
	"      FILE         input WAV, 16 bit PCM, mono or stereo ('-' for stdin)\n"
	"      -C CHANNEL   mono, left, right, sum or analytic\n"
	"                   (decode default: mono for mono files, sum for stereo files)\n"
	"      -r RATE      capture rate for listen (default: 48000)\n"
	"      -v           also print sync and failure events, with why a reception\n"
	"                   failed (signal quality, level), to stderr\n"
	"      --json       print every event as one JSON object per line\n"
	"      --save-failed DIR  record each failed reception to a WAV file in DIR\n"
	"      --save-all DIR     record every reception to a WAV file in DIR\n"
	"                   (listen only; keeps the newest 200, at most 100 MB)\n"
	"      --adif FILE  append received messages and pings to an ADIF log (listen only)\n"
	"      --mycall CALL  your call sign for STATION_CALLSIGN in the log\n"
	"      --freq MHZ   radio dial frequency for FREQ/BAND in the log\n"
	"      --band BAND  ADIF band for the log, e.g. 2m or 70cm\n"
	"      --grid LOC   your Maidenhead locator for MY_GRIDSQUARE in the log\n"
	"\n"
	"  chattergram-cli devices\n"
	"      list audio input and output devices; pass a name to -d\n"
	"      and PTT ports; pass one to --ptt-port\n"
	"\n"
	"decode exits 0 if at least one message or ping was received, 1 otherwise.\n"
	"listen runs until interrupted.\n";

[[noreturn]] void die(const std::string &msg) {
	std::cerr << "chattergram-cli: " << msg << std::endl;
	std::exit(2);
}

int parse_int(const char *opt, const char *arg) {
	if (!arg)
		die(std::string(opt) + " needs an argument");
	char *end;
	long v = std::strtol(arg, &end, 10);
	if (*arg == 0 || *end != 0)
		die(std::string(opt) + ": not a number: " + arg);
	return static_cast<int>(v);
}

bool parse_channel(const std::string &s, Channel &c, bool decoder) {
	if (s == "mono")
		c = Channel::Mono;
	else if (s == "left")
		c = Channel::Left;
	else if (s == "right")
		c = Channel::Right;
	else if (s == "sum" && decoder)
		c = Channel::Sum;
	else if (s == "analytic")
		c = Channel::Analytic;
	else
		return false;
	return true;
}

std::string json_escape(const std::string &s) {
	std::string out;
	for (unsigned char c : s) {
		switch (c) {
			case '"':
				out += "\\\"";
				break;
			case '\\':
				out += "\\\\";
				break;
			case '\n':
				out += "\\n";
				break;
			case '\r':
				out += "\\r";
				break;
			case '\t':
				out += "\\t";
				break;
			default:
				if (c < 0x20) {
					char buf[8];
					std::snprintf(buf, sizeof(buf), "\\u%04x", c);
					out += buf;
				} else {
					out += static_cast<char>(c);
				}
		}
	}
	return out;
}

// Reads a message from a file or stdin ("-"). Drops a UTF-8 byte order mark
// and trailing line breaks, which editors add but nobody means to send, and
// turns CRLF into LF.
std::string read_message(const std::string &path) {
	std::string text;
	if (path == "-") {
		text.assign(std::istreambuf_iterator<char>(std::cin), {});
	} else {
		std::ifstream f(path, std::ios::binary);
		if (!f)
			die("cannot open " + path + ": " + std::strerror(errno));
		text.assign(std::istreambuf_iterator<char>(f), {});
		if (f.bad())
			die("error reading " + path);
	}
	if (text.compare(0, 3, "\xEF\xBB\xBF") == 0)
		text.erase(0, 3);
	// Windows line endings would spend a byte of the budget per line on '\r'.
	std::string::size_type pos = 0;
	while ((pos = text.find("\r\n", pos)) != std::string::npos)
		text.erase(pos, 1);
	while (!text.empty() && (text.back() == '\n' || text.back() == '\r'))
		text.pop_back();
	return text;
}

struct Options {
	// shared
	int rate = 0;
	bool channel_given = false;
	Channel channel = Channel::Mono;
	std::string device;
	// tx
	std::string out = "chattergram.wav", call, message;
	bool have_message = false;
	EncoderSettings settings;
	PttMethod ptt = PttMethod::None;
	std::string ptt_port;
	int ptt_gpio = kCm108DefaultGpio, ptt_lead_ms = 200, ptt_tail_ms = 100;
	// rx
	std::string in;
	bool verbose = false, json = false;
	std::string adif, mycall, grid, band, record_dir;
	Recording record = Recording::Off;
	double freq = 0;
};

void set_message(Options &o, std::string message) {
	if (o.have_message)
		die("give the message only once: as an argument, with -i FILE, or as '-'");
	o.message = std::move(message);
	o.have_message = true;
}

Options parse(int argc, char **argv, bool tx, bool takes_device) {
	Options o;
	for (int i = 0; i < argc; ++i) {
		std::string a = argv[i];
		const char *next = i + 1 < argc ? argv[i + 1] : nullptr;
		if (a == "-h" || a == "--help") {
			std::cout << usage;
			std::exit(0);
		} else if (a == "-r") {
			o.rate = parse_int("-r", next), ++i;
		} else if (a == "-C" && next) {
			if (!parse_channel(argv[++i], o.channel, !tx))
				die(std::string("unknown channel: ") + argv[i]);
			o.channel_given = true;
		} else if (a == "-d" && next && takes_device) {
			o.device = argv[++i];
		} else if (tx && a == "-o" && next) {
			o.out = argv[++i];
		} else if (tx && a == "-c" && next) {
			o.call = argv[++i];
		} else if (tx && a == "-f") {
			o.settings.carrier_frequency = parse_int("-f", next), ++i;
		} else if (tx && a == "-n") {
			o.settings.noise_symbols = parse_int("-n", next), ++i;
		} else if (tx && a == "--fancy") {
			o.settings.fancy_header = true;
		} else if (tx && takes_device && a == "--ptt" && next) {
			if (!parse_ptt_method(argv[++i], o.ptt))
				die(std::string("--ptt: expected none, rts, dtr or cm108, not ") + argv[i]);
		} else if (tx && takes_device && a == "--ptt-port" && next) {
			o.ptt_port = argv[++i];
		} else if (tx && takes_device && a == "--ptt-gpio") {
			o.ptt_gpio = parse_int("--ptt-gpio", next), ++i;
			if (o.ptt_gpio < kCm108MinGpio || o.ptt_gpio > kCm108MaxGpio)
				die("--ptt-gpio: must be between 1 and 8");
		} else if (tx && takes_device && a == "--ptt-delay") {
			o.ptt_lead_ms = parse_int("--ptt-delay", next), ++i;
		} else if (tx && takes_device && a == "--ptt-tail") {
			o.ptt_tail_ms = parse_int("--ptt-tail", next), ++i;
		} else if (!tx && a == "-v") {
			o.verbose = true;
		} else if (!tx && a == "--json") {
			o.json = true;
		} else if (!tx && takes_device && (a == "--save-failed" || a == "--save-all") && next) {
			o.record_dir = argv[++i];
			o.record = a == "--save-all" ? Recording::All : Recording::Failed;
		} else if (!tx && takes_device && a == "--adif" && next) {
			o.adif = argv[++i];
		} else if (!tx && takes_device && a == "--mycall" && next) {
			o.mycall = argv[++i];
		} else if (!tx && takes_device && a == "--band" && next) {
			o.band = argv[++i];
			if (!adif_band_known(o.band))
				die("--band: not an ADIF band: " + o.band);
		} else if (!tx && takes_device && a == "--grid" && next) {
			o.grid = argv[++i];
		} else if (!tx && takes_device && a == "--freq" && next) {
			char *end;
			o.freq = std::strtod(argv[++i], &end);
			if (*end || o.freq < 0)
				die(std::string("--freq: not a frequency in MHz: ") + argv[i]);
		} else if (tx && a == "-i" && next) {
			set_message(o, read_message(argv[++i]));
		} else if (a == "-") {
			if (tx) {
				set_message(o, read_message("-"));
			} else {
				o.in = a;
			}
		} else if (a.size() > 1 && a[0] == '-') {
			die("unknown or incomplete option " + a);
		} else if (tx) {
			set_message(o, a);
		} else if (o.in.empty()) {
			o.in = a;
		} else {
			die("more than one input file given");
		}
	}
	if (!o.mycall.empty() && !validate_call_sign(o.mycall).empty())
		die("--mycall: " + validate_call_sign(o.mycall));
	if (!o.grid.empty() && !valid_gridsquare(o.grid))
		die("--grid: not a 2, 4, 6 or 8 character Maidenhead locator: " + o.grid);
	if (o.rate && !rate_supported(o.rate))
		die("unsupported sample rate " + std::to_string(o.rate));
	if (tx) {
		// Every transmission carries the station's own call sign; there is
		// no anonymous default (amateur radio requires identification).
		if (o.call.empty())
			die("-c CALL is required: your call sign");
		std::string why = validate_call_sign(o.call);
		if (!why.empty())
			die(why);
		if (o.message.size() > kPayloadMax)
			die("message is " + std::to_string(o.message.size()) + " bytes, maximum is " + std::to_string(kPayloadMax)
				+ " (a byte budget, not characters: non-ASCII characters take 2-4 bytes)");
		if (o.message.find('\0') != std::string::npos)
			die("message may not contain NUL bytes");
		if (o.settings.noise_symbols < 0)
			die("noise symbols must not be negative");
		if (o.ptt_lead_ms < 0 || o.ptt_lead_ms > 2000 || o.ptt_tail_ms < 0 || o.ptt_tail_ms > 2000)
			die("--ptt-delay and --ptt-tail must be between 0 and 2000 ms");
		if (o.ptt == PttMethod::None && !o.ptt_port.empty())
			die("--ptt-port needs --ptt rts, dtr or cm108");
	}
	return o;
}

void print_diagnostics_json(const Event &ev) {
	const Diagnostics &d = ev.diag;
	if (!d.has_preamble && !d.has_level)
		return;
	auto list = [](const float *v, int n) {
		std::string s = "[";
		for (int i = 0; i < n; ++i) {
			char buf[16];
			std::snprintf(buf, sizeof buf, "%s%.1f", i ? "," : "", v[i]);
			s += buf;
		}
		return s + "]";
	};
	char buf[64];
	if (d.has_preamble) {
		std::snprintf(buf, sizeof buf, "%.1f", d.has_payload ? d.payload_snr_db : d.preamble_snr_db);
		std::cout << ",\"snr_db\":" << buf;
		if (d.needed_snr_db > 0) {
			std::snprintf(buf, sizeof buf, "%.1f", d.needed_snr_db);
			std::cout << ",\"needed_snr_db\":" << buf;
		}
		if (d.has_payload)
			std::cout << ",\"symbol_snr_db\":" << list(d.symbol_snr_db, kDiagSymbols);
		std::cout << ",\"band_snr_db\":" << list(d.band_snr_db, kDiagBands);
		std::snprintf(buf, sizeof buf, "%.0f", d.band_low_hz);
		std::cout << ",\"band_low_hz\":" << buf;
		std::snprintf(buf, sizeof buf, "%.1f", d.band_width_hz);
		std::cout << ",\"band_width_hz\":" << buf;
	}
	if (d.has_level) {
		std::snprintf(buf, sizeof buf, "%.1f", d.peak_dbfs);
		std::cout << ",\"peak_dbfs\":" << buf;
		std::snprintf(buf, sizeof buf, "%.1f", d.signal_rms_dbfs);
		std::cout << ",\"signal_rms_dbfs\":" << buf;
		std::snprintf(buf, sizeof buf, "%.1f", d.noise_rms_dbfs);
		std::cout << ",\"noise_rms_dbfs\":" << buf;
		std::snprintf(buf, sizeof buf, "%.2f", d.clipped_percent);
		std::cout << ",\"clipped_percent\":" << buf;
	}
	auto hints = diagnosis_hints(ev);
	if (!hints.empty()) {
		std::cout << ",\"hints\":[";
		for (size_t i = 0; i < hints.size(); ++i)
			std::cout << (i ? "," : "") << "\"" << json_escape(hints[i]) << "\"";
		std::cout << "]";
	}
}

Decoder::EventHandler printer(const Options &o, int &received) {
	return [&o, &received](const Event &ev) {
		bool success = ev.type == Event::Type::Received || ev.type == Event::Type::Ping;
		received += success;
		if (o.json) {
			std::cout << "{\"event\":\"" << to_string(ev.type) << "\"";
			if (!ev.call_sign.empty())
				std::cout << ",\"call\":\"" << json_escape(ev.call_sign) << "\"";
			if (ev.type != Event::Type::PreambleFail && ev.type != Event::Type::HeapError)
				std::cout << ",\"mode\":" << ev.mode << ",\"cfo\":" << ev.cfo;
			if (ev.type == Event::Type::Received)
				std::cout << ",\"flipped_bits\":" << ev.flipped_bits
					<< ",\"message\":\"" << json_escape(ev.payload) << "\"";
			if (ev.type == Event::Type::AudioSaved)
				std::cout << ",\"path\":\"" << json_escape(ev.payload) << "\",\"failed\":" << (ev.failed ? "true" : "false");
			print_diagnostics_json(ev);
			std::cout << "}" << std::endl;
			return;
		}
		if (ev.type == Event::Type::AudioSaved) {
			std::cerr << "recorded " << (ev.failed ? "the failed reception: " : "") << ev.payload << std::endl;
			return;
		}
		if (ev.type == Event::Type::Received)
			std::cout << "[" << ev.call_sign << "] " << ev.payload << std::endl;
		else if (ev.type == Event::Type::Ping)
			std::cout << "[" << ev.call_sign << "] ping" << std::endl;
		if (!o.verbose)
			return;
		std::cerr << to_string(ev.type);
		if (!ev.call_sign.empty())
			std::cerr << " call=" << ev.call_sign;
		if (ev.type != Event::Type::PreambleFail && ev.type != Event::Type::HeapError)
			std::cerr << " mode=" << ev.mode << " cfo=" << ev.cfo << "Hz";
		if (ev.type == Event::Type::Received)
			std::cerr << " flipped_bits=" << ev.flipped_bits;
		std::cerr << std::endl;
		std::string why = diagnosis_text(ev);
		std::string::size_type pos = 0;
		while (!why.empty() && pos != std::string::npos) {
			auto end = why.find('\n', pos);
			std::cerr << "  " << why.substr(pos, end == std::string::npos ? end : end - pos) << std::endl;
			pos = end == std::string::npos ? end : end + 1;
		}
	};
}

void open_audio(AudioEngine &audio) {
	std::string err;
	if (!audio.init(err))
		die(err);
}

int cmd_encode(int argc, char **argv) {
	Options o = parse(argc, argv, true, false);
	int rate = o.rate ? o.rate : 8000;
	Wav wav;
	wav.rate = rate;
	wav.channels = channel_count(o.channel);
	wav.samples = encode(rate, o.message, o.call, o.settings, o.channel);
	if (wav.samples.empty())
		die("encoder failed");
	std::string error;
	if (!write_wav(o.out, wav, error))
		die(error);
	if (o.out != "-")
		std::cerr << "wrote " << o.out << ": " << wav.frames() / double(rate) << " s at " << rate << " Hz\n";
	return 0;
}

// Set by SIGINT/SIGTERM in send and listen.
std::atomic<bool> interrupted{false};

int cmd_send(int argc, char **argv) {
	Options o = parse(argc, argv, true, true);
	int rate = o.rate ? o.rate : 48000;
	int ch = channel_count(o.channel);
	std::vector<int16_t> samples = encode(rate, o.message, o.call, o.settings, o.channel);
	if (samples.empty())
		die("encoder failed");
	bool use_ptt = o.ptt != PttMethod::None;
	if (use_ptt)
		add_ptt_padding(samples, rate, ch, o.ptt_lead_ms, o.ptt_tail_ms);
	double seconds = samples.size() / double(ch * rate);
	AudioEngine audio;
	open_audio(audio);
	Ptt ptt;
	std::string err, note;
	// Never key the radio without the audio to send.
	if (!audio.device_present(false, o.device))
		die("output device \"" + o.device + "\" is not connected");
	if (use_ptt && !ptt.open(o.ptt, o.ptt_port, o.ptt_gpio, err))
		die("PTT: " + err);
	// Ctrl-C must not leave the radio keyed.
	std::signal(SIGINT, [](int) { interrupted = true; });
	std::signal(SIGTERM, [](int) { interrupted = true; });
	if (use_ptt && !ptt.set(true, err))
		die("PTT: " + err);
	if (!audio.play(std::move(samples), o.device, rate, ch, err, note)) {
		ptt.close();
		die(err);
	}
	if (!note.empty())
		std::cerr << "chattergram-cli: " << note << std::endl;
	std::cerr << "sending " << seconds << " s at " << rate << " Hz via " << audio.backend();
	if (use_ptt)
		std::cerr << ", PTT " << ptt_method_name(o.ptt);
	std::cerr << std::endl;
	while (!audio.playback_finished() && !interrupted)
		std::this_thread::sleep_for(std::chrono::milliseconds(10));
	if (use_ptt && !ptt.set(false, err))
		std::cerr << "chattergram-cli: PTT: " << err << std::endl;
	ptt.close();
	if (interrupted) {
		audio.stop_playback();
		std::cerr << "interrupted" << std::endl;
		return 130;
	}
	// Let the device play out what it has buffered (only the tail's silence
	// once PTT is in use).
	std::this_thread::sleep_for(std::chrono::milliseconds(250));
	audio.stop_playback();
	return 0;
}

int cmd_decode(int argc, char **argv) {
	Options o = parse(argc, argv, false, false);
	if (o.in.empty())
		die("no input file given");
	Wav wav;
	std::string error;
	if (!read_wav(o.in, wav, error))
		die(error);
	if (!rate_supported(wav.rate))
		die("unsupported sample rate " + std::to_string(wav.rate) + " (resample to 8000, 16000, 32000, 44100 or 48000)");
	if (!o.channel_given)
		o.channel = wav.channels == 1 ? Channel::Mono : Channel::Sum;
	if (channel_count(o.channel) != wav.channels)
		die("channel selection does not match the file's channel count");
	auto decoder = Decoder::create(wav.rate);
	if (!decoder)
		die("cannot create decoder");
	int received = 0;
	auto handler = printer(o, received);
	decoder->feed(wav.samples.data(), wav.frames(), o.channel, handler);
	decoder->flush(o.channel, handler);
	return received ? 0 : 1;
}

int cmd_listen(int argc, char **argv) {
	Options o = parse(argc, argv, false, true);
	if (!o.in.empty())
		die("listen takes no file; use decode for WAV files");
	int rate = o.rate ? o.rate : 48000;
	auto decoder = Decoder::create(rate);
	if (!decoder)
		die("cannot create decoder");
	decoder->set_recording(o.record_dir, o.record);
	AudioEngine audio;
	open_audio(audio);
	std::string err, note;
	int ch = channel_count(o.channel);
	if (!audio.start_capture(o.device, rate, ch, err, note))
		die(err);
	if (!note.empty())
		std::cerr << "chattergram-cli: " << note << std::endl;
	std::cerr << "listening at " << rate << " Hz via " << audio.backend() << ", Ctrl-C to stop" << std::endl;
	std::signal(SIGINT, [](int) { interrupted = true; });
	std::signal(SIGTERM, [](int) { interrupted = true; });
	int received = 0;
	auto print = printer(o, received);
	Decoder::EventHandler handler = [&](const Event &ev) {
		print(ev);
		bool log = ev.type == Event::Type::Received || ev.type == Event::Type::Ping;
		if (o.adif.empty() || !log || ev.call_sign.empty())
			return;
		AdifRecord r;
		r.call = ev.call_sign;
		r.station_callsign = o.mycall;
		for (auto &c : r.station_callsign)
			c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
		r.time = std::time(nullptr);
		r.band = o.band;
		r.freq_mhz = o.freq;
		r.my_gridsquare = o.grid;
		r.comment = ev.type == Event::Type::Ping ? "RX: ping" : "RX: " + ev.payload;
		std::string err;
		if (!adif_append(o.adif, r, CHATTERGRAM_VERSION, err))
			std::cerr << "chattergram-cli: " << err << std::endl;
	};
	std::vector<int16_t> buf(frames_per_symbol(rate) * ch);
	uint64_t overruns = 0;
	while (!interrupted) {
		size_t n = audio.read_capture(buf.data(), buf.size() / ch);
		if (n)
			decoder->feed(buf.data(), n, o.channel, handler);
		else
			std::this_thread::sleep_for(std::chrono::milliseconds(10));
		if (audio.capture_overruns() != overruns) {
			overruns = audio.capture_overruns();
			std::cerr << "chattergram-cli: input overrun, " << overruns << " frames dropped so far" << std::endl;
		}
	}
	audio.stop_capture();
	decoder->flush(o.channel, handler);
	return 0;
}

int cmd_devices() {
	AudioEngine audio;
	open_audio(audio);
	std::cout << "backend: " << audio.backend() << "\n\ninputs:\n";
	for (const auto &d : audio.capture_devices())
		std::cout << (d.is_default ? "  * " : "    ") << d.name << "\n";
	std::cout << "\noutputs:\n";
	for (const auto &d : audio.playback_devices())
		std::cout << (d.is_default ? "  * " : "    ") << d.name << "\n";
	std::cout << "\n(* = system default)\n";
	for (PttMethod m : {PttMethod::SerialRts, PttMethod::Cm108}) {
		std::cout << (m == PttMethod::Cm108 ? "\nPTT, CM108 devices (--ptt cm108):\n" : "\nPTT, serial ports (--ptt rts or dtr):\n");
		auto ports = ptt_ports(m);
		if (ports.empty())
			std::cout << "    (none found)\n";
		for (const auto &p : ports) {
			std::cout << "    " << p.id;
			if (p.name != p.id)
				std::cout << "  " << p.name;
			std::cout << "\n";
		}
	}
	return 0;
}

}

int main(int argc, char **argv) {
	if (argc < 2) {
		std::cerr << usage;
		return 2;
	}
	std::string cmd = argv[1];
	if (cmd == "encode")
		return cmd_encode(argc - 2, argv + 2);
	if (cmd == "decode")
		return cmd_decode(argc - 2, argv + 2);
	if (cmd == "send")
		return cmd_send(argc - 2, argv + 2);
	if (cmd == "listen")
		return cmd_listen(argc - 2, argv + 2);
	if (cmd == "devices")
		return cmd_devices();
	if (cmd == "-h" || cmd == "--help" || cmd == "help") {
		std::cout << usage;
		return 0;
	}
	die("unknown command " + cmd);
}
