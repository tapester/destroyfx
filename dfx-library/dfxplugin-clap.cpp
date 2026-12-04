/*------------------------------------------------------------------------
Destroy FX Library is a collection of foundation code 
for creating audio processing plug-ins.  
Copyright (C) 2026  Tapester

This file is part of the Destroy FX Library (version 1.0).

Destroy FX Library is free software:  you can redistribute it and/or modify 
it under the terms of the GNU General Public License as published by 
the Free Software Foundation, either version 2 of the License, or 
(at your option) any later version.

Destroy FX Library is distributed in the hope that it will be useful, 
but WITHOUT ANY WARRANTY; without even the implied warranty of 
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the 
GNU General Public License for more details.

You should have received a copy of the GNU General Public License 
along with Destroy FX Library.  If not, see <http://www.gnu.org/licenses/>.

To contact the author, use the contact form at http://destroyfx.org

This is where we connect the CLAP API to our DfxPlugin system.
The GUI is for macOS and Windows (DFX_CLAP_GUI).
Not yet implemented: telling the host about parameter changes made by MIDI.
------------------------------------------------------------------------*/

#include "dfxplugin.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <optional>
#include <vector>

#if defined(__SSE__)
#include <xmmintrin.h>
#endif

#ifdef DFX_CLAP_GUI
	#include "dfxguieditor.h"
	#include "lib/cvstguitimer.h"
	[[nodiscard]] std::unique_ptr<DfxGuiEditor> DFXGUI_NewEditorInstance(DGEditorListenerInstance inEffectInstance);  // from DFX_EDITOR_ENTRY
#endif

std::unique_ptr<DfxPlugin> DFX_NewClapPlugin(clap_host_t const* inHost);  // from DFX_EFFECT_ENTRY

namespace
{

struct Instance
{
	clap_plugin_t mClap {};
	clap_host_t const* mHost = nullptr;
	std::unique_ptr<DfxPlugin> mPlugin;
	// for detecting transport starts, stops and jumps
	bool mWasPlaying = false;
	std::optional<double> mExpectedBeat;
#ifdef DFX_CLAP_GUI
	std::unique_ptr<DfxGuiEditor> mEditor;
	VSTGUI::SharedPointer<VSTGUI::CVSTGUITimer> mIdleTimer;
#endif
};

Instance& instanceOf(clap_plugin_t const* inClap)
{
	return *static_cast<Instance*>(inClap->plugin_data);
}

DfxPlugin& pluginOf(clap_plugin_t const* inClap)
{
	return *instanceOf(inClap).mPlugin;
}


//-----------------------------------------------------------------------------
// audio ports: one main input and one main output

uint32_t audioPortCount(clap_plugin_t const*, bool)
{
	return 1;
}

bool audioPortGet(clap_plugin_t const*, uint32_t inIndex, bool inIsInput, clap_audio_port_info_t* outInfo)
{
	if (inIndex != 0)
	{
		return false;
	}
	*outInfo = {};
	outInfo->id = 0;
	std::snprintf(outInfo->name, sizeof(outInfo->name), "%s", inIsInput ? "input" : "output");
	outInfo->flags = CLAP_AUDIO_PORT_IS_MAIN;
	outInfo->channel_count = VST_NUM_CHANNELS;
	outInfo->port_type = (VST_NUM_CHANNELS == 2) ? CLAP_PORT_STEREO : nullptr;
	outInfo->in_place_pair = CLAP_INVALID_ID;
	return true;
}

constexpr clap_plugin_audio_ports_t kAudioPorts {audioPortCount, audioPortGet};


//-----------------------------------------------------------------------------
// parameters: CLAP values are the plain DfxParam values, and IDs are DfxPlugin parameter IDs

void applyEvents(DfxPlugin& ioPlugin, clap_input_events_t const* inEvents)
{
	for (uint32_t i = 0; i < inEvents->size(inEvents); i++)
	{
		auto const header = inEvents->get(inEvents, i);
		if ((header->space_id == CLAP_CORE_EVENT_SPACE_ID) && (header->type == CLAP_EVENT_PARAM_VALUE))
		{
			auto const event = reinterpret_cast<clap_event_param_value_t const*>(header);
			if (ioPlugin.parameterisvalid(event->param_id) && std::isfinite(event->value))
			{
				auto const value = std::clamp(event->value, ioPlugin.getparametermin_f(event->param_id),
											  ioPlugin.getparametermax_f(event->param_id));
				ioPlugin.setparameter_f(event->param_id, value);
			}
		}
	}
}

uint32_t paramCount(clap_plugin_t const* inClap)
{
	return static_cast<uint32_t>(pluginOf(inClap).getnumparameters());
}

bool paramInfo(clap_plugin_t const* inClap, uint32_t inIndex, clap_param_info_t* outInfo)
{
	auto& plugin = pluginOf(inClap);
	if (!plugin.parameterisvalid(inIndex))
	{
		return false;
	}
	*outInfo = {};
	outInfo->id = inIndex;
	outInfo->flags = CLAP_PARAM_IS_AUTOMATABLE;
	if (plugin.getparametervaluetype(inIndex) != DfxParam::ValueType::Float)
	{
		outInfo->flags |= CLAP_PARAM_IS_STEPPED;
	}
	if (plugin.hasparameterattribute(inIndex, DfxParam::kAttribute_Hidden) || plugin.hasparameterattribute(inIndex, DfxParam::kAttribute_Unused))
	{
		outInfo->flags |= CLAP_PARAM_IS_HIDDEN;
	}
	std::snprintf(outInfo->name, sizeof(outInfo->name), "%s", plugin.getparametername(inIndex).c_str());
	outInfo->min_value = plugin.getparametermin_f(inIndex);
	outInfo->max_value = plugin.getparametermax_f(inIndex);
	outInfo->default_value = plugin.getparameterdefault_f(inIndex);
	return true;
}

bool paramValue(clap_plugin_t const* inClap, clap_id inID, double* outValue)
{
	auto const& plugin = pluginOf(inClap);
	if (!plugin.parameterisvalid(inID))
	{
		return false;
	}
	*outValue = plugin.getparameter_f(inID);
	return true;
}

bool paramValueToText(clap_plugin_t const* inClap, clap_id inID, double inValue, char* outText, uint32_t inSize)
{
	auto& plugin = pluginOf(inClap);
	if (!plugin.parameterisvalid(inID))
	{
		return false;
	}
	if (plugin.getparameterusevaluestrings(inID))
	{
		auto const text = plugin.getparametervaluestring(inID, std::llround(inValue));
		if (text)
		{
			std::snprintf(outText, inSize, "%s", text->c_str());
		}
		return text.has_value();
	}
	switch (plugin.getparametervaluetype(inID))
	{
		case DfxParam::ValueType::Boolean:
			std::snprintf(outText, inSize, "%s", (inValue >= 0.5) ? "on" : "off");
			break;
		case DfxParam::ValueType::Int:
			std::snprintf(outText, inSize, "%lld", std::llround(inValue));
			break;
		default:
			std::snprintf(outText, inSize, "%.3f %s", inValue, plugin.getparameterunitstring(inID).c_str());
			break;
	}
	return true;
}

bool paramTextToValue(clap_plugin_t const* inClap, clap_id inID, char const* inText, double* outValue)
{
	auto& plugin = pluginOf(inClap);
	if (!plugin.parameterisvalid(inID))
	{
		return false;
	}
	if (plugin.getparameterusevaluestrings(inID))
	{
		for (auto i = plugin.getparametermin_i(inID); i <= plugin.getparametermax_i(inID); i++)
		{
			if (plugin.getparametervaluestring(inID, i) == inText)
			{
				*outValue = static_cast<double>(i);
				return true;
			}
		}
		return false;
	}
	if (plugin.getparametervaluetype(inID) == DfxParam::ValueType::Boolean)
	{
		*outValue = (std::strcmp(inText, "on") == 0) ? 1. : 0.;
		return (*outValue == 1.) || (std::strcmp(inText, "off") == 0);
	}
	char* end = nullptr;
	*outValue = std::strtod(inText, &end);
	return end != inText;
}

void sendEditorChanges(DfxPlugin& ioPlugin, clap_output_events_t const* outEvents)
{
	std::unique_lock const lock(ioPlugin.mClapEditsMutex, std::try_to_lock);  // never block the audio thread
	if (!lock)
	{
		return;
	}
	size_t sent = 0;
	for (auto const& edit : ioPlugin.mClapEdits)
	{
		bool pushed = false;
		if (edit.mType == CLAP_EVENT_PARAM_VALUE)
		{
			clap_event_param_value_t const event {{sizeof(event), 0, CLAP_CORE_EVENT_SPACE_ID, edit.mType, 0},
												  edit.mParameterID, nullptr, -1, -1, -1, -1, edit.mValue};
			pushed = outEvents->try_push(outEvents, &event.header);
		}
		else
		{
			clap_event_param_gesture_t const event {{sizeof(event), 0, CLAP_CORE_EVENT_SPACE_ID, edit.mType, 0}, edit.mParameterID};
			pushed = outEvents->try_push(outEvents, &event.header);
		}
		if (!pushed)
		{
			break;  // keep the rest for next time
		}
		sent++;
	}
	ioPlugin.mClapEdits.erase(ioPlugin.mClapEdits.begin(), ioPlugin.mClapEdits.begin() + static_cast<std::ptrdiff_t>(sent));
}

void paramFlush(clap_plugin_t const* inClap, clap_input_events_t const* inEvents, clap_output_events_t const* outEvents)
{
	applyEvents(pluginOf(inClap), inEvents);
	sendEditorChanges(pluginOf(inClap), outEvents);
}

constexpr clap_plugin_params_t kParams {paramCount, paramInfo, paramValue, paramValueToText, paramTextToValue, paramFlush};


//-----------------------------------------------------------------------------
// MIDI

#if TARGET_PLUGIN_USES_MIDI

uint32_t notePortCount(clap_plugin_t const*, bool inIsInput)
{
	return inIsInput ? 1 : 0;
}

bool notePortGet(clap_plugin_t const*, uint32_t inIndex, bool inIsInput, clap_note_port_info_t* outInfo)
{
	if (!inIsInput || (inIndex != 0))
	{
		return false;
	}
	*outInfo = {};
	outInfo->id = 0;
	outInfo->supported_dialects = CLAP_NOTE_DIALECT_CLAP | CLAP_NOTE_DIALECT_MIDI;
	outInfo->preferred_dialect = CLAP_NOTE_DIALECT_MIDI;  // the only one that carries pitchbend
	std::snprintf(outInfo->name, sizeof(outInfo->name), "MIDI input");
	return true;
}

constexpr clap_plugin_note_ports_t kNotePorts {notePortCount, notePortGet};

void handleMidi(DfxPlugin& ioPlugin, uint8_t const (&inData)[3], size_t inOffset)
{
	int const channel = inData[0] & 0x0F;
	int const status = inData[0] & 0xF0;
	int const byte1 = inData[1] & 0x7F;
	int const byte2 = inData[2] & 0x7F;
	switch (status)
	{
		case DfxMidi::kStatus_NoteOn:
			if (byte2 > 0)
			{
				ioPlugin.handlemidi_noteon(channel, byte1, byte2, inOffset);
				break;
			}
			[[fallthrough]];
		case DfxMidi::kStatus_NoteOff:
			ioPlugin.handlemidi_noteoff(channel, byte1, byte2, inOffset);
			break;
		case DfxMidi::kStatus_ChannelAftertouch:
			ioPlugin.handlemidi_channelaftertouch(channel, byte1, inOffset);
			break;
		case DfxMidi::kStatus_PitchBend:
			ioPlugin.handlemidi_pitchbend(channel, byte1, byte2, inOffset);
			break;
		case DfxMidi::kStatus_CC:
			if (byte1 == DfxMidi::kCC_AllNotesOff)
			{
				ioPlugin.handlemidi_allnotesoff(channel, inOffset);
			}
			else
			{
				ioPlugin.handlemidi_cc(channel, byte1, byte2, inOffset);
			}
			break;
		case DfxMidi::kStatus_ProgramChange:
			ioPlugin.loadpreset(static_cast<size_t>(byte1));  // ignores out-of-range numbers
			break;
		default:
			break;
	}
}

void queueMidiEvents(DfxPlugin& ioPlugin, clap_input_events_t const* inEvents, uint32_t inNumFrames)
{
	for (uint32_t i = 0; i < inEvents->size(inEvents); i++)
	{
		auto const header = inEvents->get(inEvents, i);
		if (header->space_id != CLAP_CORE_EVENT_SPACE_ID)
		{
			continue;
		}
		size_t const offset = std::min(header->time, inNumFrames - 1);
		if (header->type == CLAP_EVENT_MIDI)
		{
			handleMidi(ioPlugin, reinterpret_cast<clap_event_midi_t const*>(header)->data, offset);
		}
		else if ((header->type == CLAP_EVENT_NOTE_ON) || (header->type == CLAP_EVENT_NOTE_OFF) || (header->type == CLAP_EVENT_NOTE_CHOKE))
		{
			auto const note = reinterpret_cast<clap_event_note_t const*>(header);
			int const channel = std::clamp<int>(note->channel, 0, 15);
			bool const isOn = (header->type == CLAP_EVENT_NOTE_ON);
			int const velocity = std::clamp(static_cast<int>(std::lround(note->velocity * 127.)), isOn ? 1 : 0, 127);
			if ((note->key < 0) && !isOn)  // wildcard
			{
				ioPlugin.handlemidi_allnotesoff(channel, offset);
			}
			else if ((note->key >= 0) && (note->key <= 127))
			{
				isOn ? ioPlugin.handlemidi_noteon(channel, note->key, velocity, offset)
					 : ioPlugin.handlemidi_noteoff(channel, note->key, velocity, offset);
			}
		}
	}
}
#endif  // TARGET_PLUGIN_USES_MIDI


//-----------------------------------------------------------------------------
// saved state

#if !TARGET_PLUGIN_USES_MIDI
constexpr char kParamStateMagic[4] = {'D', 'F', 'X', 'P'};
constexpr size_t kParamStateHeaderSize = 8;  // magic and the number of parameters
#endif

bool stateSave(clap_plugin_t const* inClap, clap_ostream_t const* inStream) noexcept
try
{
#if TARGET_PLUGIN_USES_MIDI
	auto const data = pluginOf(inClap).saveCurrentSettings();
#else
	// plugins without settings data: just the parameter values
	auto& plugin = pluginOf(inClap);
	auto const numParameters = static_cast<uint32_t>(plugin.getnumparameters());
	std::vector<std::byte> data(kParamStateHeaderSize + (numParameters * sizeof(double)));
	std::memcpy(data.data(), kParamStateMagic, 4);
	std::memcpy(data.data() + 4, &numParameters, sizeof(numParameters));
	for (uint32_t i = 0; i < numParameters; i++)
	{
		auto const value = plugin.getparameter_f(i);
		std::memcpy(data.data() + kParamStateHeaderSize + (i * sizeof(double)), &value, sizeof(value));
	}
#endif
	for (size_t written = 0; written < data.size();)
	{
		auto const result = inStream->write(inStream, data.data() + written, data.size() - written);
		if (result <= 0)
		{
			return false;
		}
		written += static_cast<size_t>(result);
	}
	return !data.empty();
}
catch (...)
{
	return false;
}

bool stateLoad(clap_plugin_t const* inClap, clap_istream_t const* inStream) noexcept
try
{
	constexpr size_t kMaxStateSize = 1 << 20;  // far beyond any real settings data
	std::vector<std::byte> data;
	std::byte chunk[4096];
	while (true)
	{
		auto const result = inStream->read(inStream, chunk, sizeof(chunk));
		if (result == 0)
		{
			break;
		}
		if ((result < 0) || ((data.size() + static_cast<size_t>(result)) > kMaxStateSize))
		{
			return false;
		}
		data.insert(data.end(), chunk, chunk + result);
	}
	auto& instance = instanceOf(inClap);
	// the header check rejects other plugins' data before restore() looks any further
#if TARGET_PLUGIN_USES_MIDI
	if (!instance.mPlugin->settingsMinimalValidate(data.data(), data.size()) || !instance.mPlugin->restoreCurrentSettings(data))
	{
		return false;
	}
#else
	auto& plugin = *instance.mPlugin;
	uint32_t numParameters = 0;
	if ((data.size() < kParamStateHeaderSize) || (std::memcmp(data.data(), kParamStateMagic, 4) != 0))
	{
		return false;
	}
	std::memcpy(&numParameters, data.data() + 4, sizeof(numParameters));
	if ((numParameters != plugin.getnumparameters()) || (data.size() != (kParamStateHeaderSize + (numParameters * sizeof(double)))))
	{
		return false;
	}
	for (uint32_t i = 0; i < numParameters; i++)
	{
		double value = 0.0;
		std::memcpy(&value, data.data() + kParamStateHeaderSize + (i * sizeof(double)), sizeof(value));
		plugin.setparameter_f(i, std::clamp(value, plugin.getparametermin_f(i), plugin.getparametermax_f(i)));
	}
#endif
	auto const host = instance.mHost;
	if (auto const hostParams = static_cast<clap_host_params_t const*>(host->get_extension(host, CLAP_EXT_PARAMS)))
	{
		hostParams->rescan(host, CLAP_PARAM_RESCAN_VALUES);
	}
	return true;
}
catch (...)
{
	return false;
}

constexpr clap_plugin_state_t kState {stateSave, stateLoad};


#ifdef DFX_CLAP_GUI
//-----------------------------------------------------------------------------
// GUI: the VSTGUI editor, embedded in the host's NSView or HWND

#if TARGET_OS_WIN32
constexpr auto kWindowAPI = CLAP_WINDOW_API_WIN32;
#else
constexpr auto kWindowAPI = CLAP_WINDOW_API_COCOA;
#endif

bool guiIsAPISupported(clap_plugin_t const*, char const* inAPI, bool inIsFloating)
{
	return !inIsFloating && (std::strcmp(inAPI, kWindowAPI) == 0);
}

bool guiGetPreferredAPI(clap_plugin_t const*, char const** outAPI, bool* outIsFloating)
{
	*outAPI = kWindowAPI;
	*outIsFloating = false;
	return true;
}

void guiDestroy(clap_plugin_t const* inClap)
{
	auto& instance = instanceOf(inClap);
	instance.mIdleTimer = nullptr;  // stops it
	if (instance.mEditor && instance.mEditor->IsOpen())
	{
		instance.mEditor->close();
	}
	instance.mEditor.reset();
}

bool guiCreate(clap_plugin_t const* inClap, char const* inAPI, bool inIsFloating) noexcept
try
{
	auto& instance = instanceOf(inClap);
	if (!guiIsAPISupported(inClap, inAPI, inIsFloating) || instance.mEditor)
	{
		return false;
	}
	instance.mEditor = DFXGUI_NewEditorInstance(instance.mPlugin.get());
	return true;
}
catch (...)
{
	return false;
}

bool guiSetScale(clap_plugin_t const*, double)
{
	return false;  // Cocoa uses logical pixels; shortcut: no HiDPI scaling on Windows, add if the editor is too small
}

bool guiGetSize(clap_plugin_t const* inClap, uint32_t* outWidth, uint32_t* outHeight)
{
	auto const& editor = instanceOf(inClap).mEditor;
	VSTGUI::ERect* rect = nullptr;
	if (!editor || !editor->getRect(&rect) || (rect->right <= rect->left) || (rect->bottom <= rect->top))
	{
		return false;
	}
	*outWidth = static_cast<uint32_t>(rect->right - rect->left);
	*outHeight = static_cast<uint32_t>(rect->bottom - rect->top);
	return true;
}

bool guiCanResize(clap_plugin_t const*)
{
	return false;
}

bool guiGetResizeHints(clap_plugin_t const*, clap_gui_resize_hints_t*)
{
	return false;
}

bool guiAdjustSize(clap_plugin_t const* inClap, uint32_t* ioWidth, uint32_t* ioHeight)
{
	return guiGetSize(inClap, ioWidth, ioHeight);
}

bool guiSetSize(clap_plugin_t const* inClap, uint32_t inWidth, uint32_t inHeight)
{
	uint32_t width = 0, height = 0;
	return guiGetSize(inClap, &width, &height) && (width == inWidth) && (height == inHeight);
}

bool guiSetParent(clap_plugin_t const* inClap, clap_window_t const* inWindow) noexcept
try
{
	auto& instance = instanceOf(inClap);
	// "ptr" is the NSView or HWND, whichever the platform has
	if (!instance.mEditor || instance.mEditor->IsOpen() || !inWindow->ptr || !instance.mEditor->open(inWindow->ptr))
	{
		return false;
	}
	instance.mIdleTimer = VSTGUI::makeOwned<VSTGUI::CVSTGUITimer>(
		[editor = instance.mEditor.get()](VSTGUI::CVSTGUITimer*) { editor->idle(); }, 1000 / 30);
	return true;
}
catch (...)
{
	return false;
}

bool guiSetTransient(clap_plugin_t const*, clap_window_t const*)
{
	return false;
}

void guiSuggestTitle(clap_plugin_t const*, char const*) {}

// the host shows and hides its own parent view
bool guiShow(clap_plugin_t const*)
{
	return true;
}

bool guiHide(clap_plugin_t const*)
{
	return true;
}

constexpr clap_plugin_gui_t kGui {guiIsAPISupported, guiGetPreferredAPI, guiCreate, guiDestroy, guiSetScale, guiGetSize,
								  guiCanResize, guiGetResizeHints, guiAdjustSize, guiSetSize, guiSetParent, guiSetTransient,
								  guiSuggestTitle, guiShow, guiHide};
#endif  // DFX_CLAP_GUI


//-----------------------------------------------------------------------------
// plugin

bool init(clap_plugin_t const* inClap) noexcept
try
{
	auto& instance = instanceOf(inClap);
	instance.mPlugin = DFX_NewClapPlugin(instance.mHost);
	instance.mPlugin->mClapHost = instance.mHost;
	instance.mPlugin->do_PostConstructor();
	return true;
}
catch (...)
{
	return false;
}

void destroy(clap_plugin_t const* inClap)
{
	auto const instance = &instanceOf(inClap);
#ifdef DFX_CLAP_GUI
	guiDestroy(inClap);  // in case the host skipped it
#endif
	if (instance->mPlugin)
	{
		instance->mPlugin->do_PreDestructor();
	}
	delete instance;
}

bool activate(clap_plugin_t const* inClap, double inSampleRate, uint32_t, uint32_t inMaxFrames) noexcept
try
{
	auto& plugin = pluginOf(inClap);
	plugin.mClapSampleRate = inSampleRate;
	plugin.mClapMaxFrames = inMaxFrames;
	plugin.do_initialize();
	return true;
}
catch (...)
{
	return false;
}

void deactivate(clap_plugin_t const* inClap)
{
	pluginOf(inClap).do_cleanup();
}

bool startProcessing(clap_plugin_t const*)
{
	return true;
}

void stopProcessing(clap_plugin_t const*) {}

void reset(clap_plugin_t const* inClap)
{
	auto& instance = instanceOf(inClap);
	instance.mWasPlaying = false;
	instance.mExpectedBeat.reset();
	instance.mPlugin->do_reset();
}

// like the other APIs' flag: playback started, stopped, or jumped since the previous block
bool playbackChanged(Instance& ioInstance, clap_event_transport_t const* inTransport, uint32_t inNumFrames, double inSampleRate)
{
	if (!inTransport)
	{
		return false;
	}
	bool const isPlaying = inTransport->flags & CLAP_TRANSPORT_IS_PLAYING;
	bool changed = (isPlaying != ioInstance.mWasPlaying);
	ioInstance.mWasPlaying = isPlaying;

	std::optional<double> beat;
	if (inTransport->flags & CLAP_TRANSPORT_HAS_BEATS_TIMELINE)
	{
		beat = static_cast<double>(inTransport->song_pos_beats) / static_cast<double>(CLAP_BEATTIME_FACTOR);
	}
	constexpr double kJumpThresholdBeats = 1. / 32.;  // tolerates rounding and tempo ramps
	if (beat && ioInstance.mExpectedBeat && (std::fabs(*beat - *ioInstance.mExpectedBeat) > kJumpThresholdBeats))
	{
		changed = true;
	}
	ioInstance.mExpectedBeat = beat;
	if (beat && isPlaying && (inTransport->flags & CLAP_TRANSPORT_HAS_TEMPO))
	{
		*ioInstance.mExpectedBeat += static_cast<double>(inNumFrames) / inSampleRate * inTransport->tempo / 60.;
	}
	return changed;
}

// Turns denormals into zero while processing and restores the host's setting afterward. Hosts of
// the other formats do this themselves, and clap-validator fails any subnormal sample in the output.
class DenormalsFlushedToZero
{
public:
	DenormalsFlushedToZero() noexcept
	{
#if defined(__SSE__)
		mSaved = _mm_getcsr();
		_mm_setcsr(mSaved | 0x8040);  // flush-to-zero and denormals-are-zero
#elif defined(__aarch64__)
		asm volatile("mrs %0, fpcr" : "=r"(mSaved));
		asm volatile("msr fpcr, %0" : : "r"(mSaved | (1ULL << 24)));  // FZ
#endif
	}
	~DenormalsFlushedToZero()
	{
#if defined(__SSE__)
		_mm_setcsr(mSaved);
#elif defined(__aarch64__)
		asm volatile("msr fpcr, %0" : : "r"(mSaved));
#endif
	}
	DenormalsFlushedToZero(DenormalsFlushedToZero const&) = delete;
	DenormalsFlushedToZero& operator=(DenormalsFlushedToZero const&) = delete;

private:
#if defined(__SSE__)
	unsigned int mSaved;
#elif defined(__aarch64__)
	uint64_t mSaved;
#endif
};

clap_process_status process(clap_plugin_t const* inClap, clap_process_t const* inProcess)
{
	DenormalsFlushedToZero const flushDenormals;
	auto& plugin = pluginOf(inClap);

	// shortcut: parameter events take effect at the start of the block; split the block at event times for sample accuracy
	applyEvents(plugin, inProcess->in_events);
	sendEditorChanges(plugin, inProcess->out_events);

	if (inProcess->frames_count == 0)
	{
		return CLAP_PROCESS_CONTINUE;
	}
	if ((inProcess->audio_inputs_count < 1) || (inProcess->audio_outputs_count < 1)
		|| (inProcess->audio_inputs[0].channel_count < VST_NUM_CHANNELS) || (inProcess->audio_outputs[0].channel_count < VST_NUM_CHANNELS)
		|| !inProcess->audio_inputs[0].data32 || !inProcess->audio_outputs[0].data32)
	{
		return CLAP_PROCESS_ERROR;
	}

#if TARGET_PLUGIN_USES_MIDI
	queueMidiEvents(plugin, inProcess->in_events, inProcess->frames_count);
#endif
	plugin.mClapTransport = inProcess->transport;
	plugin.mClapPlaybackChanged = playbackChanged(instanceOf(inClap), inProcess->transport, inProcess->frames_count, plugin.mClapSampleRate);

	plugin.preprocessaudio(inProcess->frames_count);
#if TARGET_PLUGIN_USES_DSPCORE
	plugin.processdspcores({inProcess->audio_inputs[0].data32, VST_NUM_CHANNELS},
						   {inProcess->audio_outputs[0].data32, VST_NUM_CHANNELS}, inProcess->frames_count);
#else
	plugin.processaudioforclap({inProcess->audio_inputs[0].data32, VST_NUM_CHANNELS},
							   {inProcess->audio_outputs[0].data32, VST_NUM_CHANNELS}, inProcess->frames_count);
#endif
	plugin.postprocessaudio();
	plugin.mClapTransport = nullptr;
	return CLAP_PROCESS_CONTINUE;
}

void const* getExtension(clap_plugin_t const*, char const* inID)
{
	if (std::strcmp(inID, CLAP_EXT_AUDIO_PORTS) == 0)
	{
		return &kAudioPorts;
	}
	if (std::strcmp(inID, CLAP_EXT_PARAMS) == 0)
	{
		return &kParams;
	}
#if TARGET_PLUGIN_USES_MIDI
	if (std::strcmp(inID, CLAP_EXT_NOTE_PORTS) == 0)
	{
		return &kNotePorts;
	}
#endif
	if (std::strcmp(inID, CLAP_EXT_STATE) == 0)
	{
		return &kState;
	}
#ifdef DFX_CLAP_GUI
	if (std::strcmp(inID, CLAP_EXT_GUI) == 0)
	{
		return &kGui;
	}
#endif
	return nullptr;
}

void onMainThread(clap_plugin_t const*) {}


//-----------------------------------------------------------------------------
// factory and entry point

constexpr char const* kFeatures[] = {CLAP_PLUGIN_FEATURE_AUDIO_EFFECT, CLAP_PLUGIN_FEATURE_STEREO, nullptr};

char const* versionString()
{
	static auto const version = std::to_string(PLUGIN_VERSION_MAJOR) + "." + std::to_string(PLUGIN_VERSION_MINOR)
								+ "." + std::to_string(PLUGIN_VERSION_BUGFIX);
	return version.c_str();
}

clap_plugin_descriptor_t const* descriptor()
{
	static clap_plugin_descriptor_t const result
	{
		CLAP_VERSION_INIT, PLUGIN_BUNDLE_IDENTIFIER, PLUGIN_NAME_STRING, PLUGIN_CREATOR_NAME_STRING,
		PLUGIN_HOMEPAGE_URL, "", "", versionString(), PLUGIN_NAME_STRING, kFeatures
	};
	return &result;
}

uint32_t factoryCount(clap_plugin_factory_t const*)
{
	return 1;
}

clap_plugin_descriptor_t const* factoryDescriptor(clap_plugin_factory_t const*, uint32_t inIndex)
{
	return (inIndex == 0) ? descriptor() : nullptr;
}

clap_plugin_t const* factoryCreate(clap_plugin_factory_t const*, clap_host_t const* inHost, char const* inID) noexcept
try
{
	if (std::strcmp(inID, descriptor()->id) != 0)
	{
		return nullptr;
	}
	auto const instance = new Instance;
	instance->mHost = inHost;
	instance->mClap = {descriptor(), instance, init, destroy, activate, deactivate, startProcessing,
					   stopProcessing, reset, process, getExtension, onMainThread};
	return &instance->mClap;
}
catch (...)
{
	return nullptr;
}

constexpr clap_plugin_factory_t kFactory {factoryCount, factoryDescriptor, factoryCreate};

}  // namespace


extern "C" CLAP_EXPORT clap_plugin_entry_t const clap_entry
{
	CLAP_VERSION_INIT,
	[](char const*) { return true; },
	[]() {},
	[](char const* inFactoryID) -> void const*
	{
		return (std::strcmp(inFactoryID, CLAP_PLUGIN_FACTORY_ID) == 0) ? &kFactory : nullptr;
	}
};
