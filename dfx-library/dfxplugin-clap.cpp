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
Not yet implemented: transport, MIDI, saved state, GUI.
------------------------------------------------------------------------*/

#include "dfxplugin.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>

std::unique_ptr<DfxPlugin> DFX_NewClapPlugin(clap_host_t const* inHost);  // from DFX_EFFECT_ENTRY

namespace
{

struct Instance
{
	clap_plugin_t mClap {};
	clap_host_t const* mHost = nullptr;
	std::unique_ptr<DfxPlugin> mPlugin;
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

void paramFlush(clap_plugin_t const* inClap, clap_input_events_t const* inEvents, clap_output_events_t const*)
{
	applyEvents(pluginOf(inClap), inEvents);
}

constexpr clap_plugin_params_t kParams {paramCount, paramInfo, paramValue, paramValueToText, paramTextToValue, paramFlush};


//-----------------------------------------------------------------------------
// plugin

bool init(clap_plugin_t const* inClap) noexcept
try
{
	auto& instance = instanceOf(inClap);
	instance.mPlugin = DFX_NewClapPlugin(instance.mHost);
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
	pluginOf(inClap).do_reset();
}

clap_process_status process(clap_plugin_t const* inClap, clap_process_t const* inProcess)
{
	auto& plugin = pluginOf(inClap);

	// shortcut: parameter events take effect at the start of the block; split the block at event times for sample accuracy
	applyEvents(plugin, inProcess->in_events);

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

	plugin.preprocessaudio(inProcess->frames_count);
	plugin.processaudio({inProcess->audio_inputs[0].data32, VST_NUM_CHANNELS},
						{inProcess->audio_outputs[0].data32, VST_NUM_CHANNELS}, inProcess->frames_count);
	plugin.postprocessaudio();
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
