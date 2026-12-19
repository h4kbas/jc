/* Dispatch wrappers and static constants for javax.print/javax.sound. */
#include "jc_ps_internal.h"
#include <string.h>
#include <stdlib.h>

static int64_t s_cstr(const char *s) {
  return s ? jc_string_from_utf8(s, (int32_t)strlen(s)) : 0;
}

int64_t jc_ps_static_str(int32_t idx) {
  int n = (int)(sizeof(ps_str_specs) / sizeof(ps_str_specs[0]));
  if (idx < 0 || idx >= n) return s_cstr("");
  return s_cstr(ps_str_specs[idx]);
}

static int64_t ps_obj_cache[512];
int64_t jc_ps_static_obj(int32_t idx) {
  int n = (int)(sizeof(ps_obj_specs) / sizeof(ps_obj_specs[0]));
  if (idx < 0 || idx >= n) return 0;
  if (idx < 512 && ps_obj_cache[idx]) return ps_obj_cache[idx];
  const char *spec = ps_obj_specs[idx];
  int64_t o;
  if (!strncmp(spec, "flavor|", 7) || !strncmp(spec, "enum|", 5) || !strncmp(spec, "mediasize|", 10))
    o = jc_pr_static_obj_spec(spec);
  else
    o = jc_snd_static_obj_spec(spec);
  if (idx < 512) ps_obj_cache[idx] = o;
  return o;
}

#define PS_CALL(OP, O) \
  ((OP) < PS_snd_UnsupportedAudioFileException_init ? jc_pr_dispatch((OP), (O), a0,a1,a2,a3,a4,a5,a6,a7,a8,a9,a10,a11,a12,a13) \
             : jc_snd_dispatch((OP), (O), a0,a1,a2,a3,a4,a5,a6,a7,a8,a9,a10,a11,a12,a13))
int32_t jc_ps_i(int64_t o, JC_PS_A14, int32_t op) { return (int32_t)PS_CALL(op, o); }
int64_t jc_ps_l(int64_t o, JC_PS_A14, int32_t op) { return PS_CALL(op, o); }
void jc_ps_v(int64_t o, JC_PS_A14, int32_t op) { (void)PS_CALL(op, o); }
int32_t jc_pss_i(JC_PS_A14, int32_t op) { return (int32_t)PS_CALL(op, 0); }
int64_t jc_pss_l(JC_PS_A14, int32_t op) { return PS_CALL(op, 0); }
void jc_pss_v(JC_PS_A14, int32_t op) { (void)PS_CALL(op, 0); }


int64_t jc_ps_obj_toString(int64_t o) {
  if (!o) return 0;
  const char *cn = jc_class_of(o)->name;
  int64_t z = 0;
  if (!strncmp(cn, "javax/print/", 12)) {
    if (!strncmp(cn, "javax/print/DocFlavor", 21))
      return jc_pr_dispatch(PS_pr_DocFlavor_toString, o, z,z,z,z,z,z,z,z,z,z,z,z,z,z);
    if (!strncmp(cn, "javax/print/event/", 18))
      return jc_pr_dispatch(PS_pr_event_PrintEvent_toString, o, z,z,z,z,z,z,z,z,z,z,z,z,z,z);
    if (!strcmp(cn, "javax/print/attribute/standard/MediaSize") ||
        !strcmp(cn, "javax/print/attribute/Size2DSyntax"))
      return jc_pr_dispatch(PS_Size2D_toString, o, z,z,z,z,z,z,z,z,z,z,z,z,z,z);
    if (!strcmp(cn, "javax/print/attribute/TextSyntax") || strstr(cn, "/JobName") ||
        strstr(cn, "/DocumentName") || strstr(cn, "/RequestingUserName") ||
        strstr(cn, "/PrinterName") || strstr(cn, "/PrinterInfo") ||
        strstr(cn, "/PrinterLocation") || strstr(cn, "/JobOriginatingUserName") ||
        strstr(cn, "/OutputDeviceAssigned"))
      return jc_pr_dispatch(PS_TextSyntax_toString, o, z,z,z,z,z,z,z,z,z,z,z,z,z,z);
    if (!strcmp(cn, "javax/print/attribute/IntegerSyntax") || strstr(cn, "/Copies") ||
        strstr(cn, "/JobPriority") || strstr(cn, "/JobImpressions") ||
        strstr(cn, "/JobMediaSheets") || strstr(cn, "/NumberOfDocuments") ||
        strstr(cn, "/NumberOfInterveningJobs") || strstr(cn, "/QueuedJobCount") ||
        strstr(cn, "/JobImpressionsCompleted"))
      return jc_pr_dispatch(PS_IntSyntax_toString, o, z,z,z,z,z,z,z,z,z,z,z,z,z,z);
    if (!strcmp(cn, "javax/print/attribute/EnumSyntax") || strstr(cn, "/standard/Media") ||
        strstr(cn, "/OrientationRequested") || strstr(cn, "/Chromaticity") ||
        strstr(cn, "/PrintQuality") || strstr(cn, "/Sides") ||
        strstr(cn, "/Finishings") || strstr(cn, "/SheetCollate") ||
        strstr(cn, "/PrinterState") || strstr(cn, "/PrinterIsAcceptingJobs") ||
        strstr(cn, "/ColorSupported") || strstr(cn, "/JobState") ||
        strstr(cn, "/PrinterStateReason") || strstr(cn, "/JobStateReason"))
      return jc_pr_dispatch(PS_EnumSyntax_toString, o, z,z,z,z,z,z,z,z,z,z,z,z,z,z);
    if (strstr(cn, "Syntax") || strstr(cn, "/Destination"))
      return jc_pr_dispatch(PS_Syntax_toString, o, z,z,z,z,z,z,z,z,z,z,z,z,z,z);
    return 0;
  }
  if (!strncmp(cn, "javax/sound/", 12)) {
    if (!strcmp(cn, "javax/sound/sampled/AudioFormat"))
      return jc_snd_dispatch(PS_snd_AudioFormat_toString, o, z,z,z,z,z,z,z,z,z,z,z,z,z,z);
    if (!strcmp(cn, "javax/sound/sampled/AudioFormat$Encoding"))
      return jc_snd_dispatch(PS_snd_AudioFormat_Encoding_toString, o, z,z,z,z,z,z,z,z,z,z,z,z,z,z);
    if (!strcmp(cn, "javax/sound/sampled/AudioFileFormat"))
      return jc_snd_dispatch(PS_snd_AudioFileFormat_toString, o, z,z,z,z,z,z,z,z,z,z,z,z,z,z);
    if (!strcmp(cn, "javax/sound/sampled/AudioFileFormat$Type"))
      return jc_snd_dispatch(PS_snd_AudioFileFormat_Type_toString, o, z,z,z,z,z,z,z,z,z,z,z,z,z,z);
    if (!strcmp(cn, "javax/sound/sampled/Line$Info"))
      return jc_snd_dispatch(PS_snd_Line_Info_toString, o, z,z,z,z,z,z,z,z,z,z,z,z,z,z);
    if (!strcmp(cn, "javax/sound/sampled/DataLine$Info"))
      return jc_snd_dispatch(PS_DataLineInfo_toString, o, z,z,z,z,z,z,z,z,z,z,z,z,z,z);
    if (!strcmp(cn, "javax/sound/sampled/LineEvent"))
      return jc_snd_dispatch(PS_snd_LineEvent_toString, o, z,z,z,z,z,z,z,z,z,z,z,z,z,z);
    if (!strcmp(cn, "javax/sound/sampled/LineEvent$Type"))
      return jc_snd_dispatch(PS_snd_LineEvent_Type_toString, o, z,z,z,z,z,z,z,z,z,z,z,z,z,z);
    if (!strcmp(cn, "javax/sound/sampled/Mixer$Info") ||
        !strcmp(cn, "javax/sound/midi/MidiDevice$Info") ||
        strstr(cn, "Control$Type") || !strcmp(cn, "javax/sound/midi/Sequencer$SyncMode"))
      return jc_snd_dispatch(PS_Info_toString, o, z,z,z,z,z,z,z,z,z,z,z,z,z,z);
    if (strstr(cn, "Control"))
      return jc_snd_dispatch(PS_Control_toString, o, z,z,z,z,z,z,z,z,z,z,z,z,z,z);
    return 0;
  }
  return 0;
}
