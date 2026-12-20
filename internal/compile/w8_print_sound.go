package compile

import "fmt"

// Code in this file implements the javax.print and javax.sound
// (sampled + MIDI) surfaces. Runtime implementation lives in
// runtime/jc_print.c, runtime/jc_sound.c and runtime/jc_ps_dispatch.c.

var psReq = []string{
	"[B",
	"[C",
	"[F",
	"[I",
	"[Ljava/lang/Class;",
	"[Ljava/lang/Object;",
	"[Ljava/lang/String;",
	"[Ljavax/print/DocFlavor;",
	"[Ljavax/print/MultiDocPrintService;",
	"[Ljavax/print/PrintService;",
	"[Ljavax/print/StreamPrintServiceFactory;",
	"[Ljavax/print/attribute/Attribute;",
	"[Ljavax/print/attribute/DocAttribute;",
	"[Ljavax/print/attribute/PrintJobAttribute;",
	"[Ljavax/print/attribute/PrintRequestAttribute;",
	"[Ljavax/print/attribute/PrintServiceAttribute;",
	"[Ljavax/sound/midi/Instrument;",
	"[Ljavax/sound/midi/MidiChannel;",
	"[Ljavax/sound/midi/MidiDevice$Info;",
	"[Ljavax/sound/midi/MidiEvent;",
	"[Ljavax/sound/midi/Patch;",
	"[Ljavax/sound/midi/Sequencer$SyncMode;",
	"[Ljavax/sound/midi/SoundbankResource;",
	"[Ljavax/sound/midi/Track;",
	"[Ljavax/sound/midi/VoiceStatus;",
	"[Ljavax/sound/sampled/AudioFileFormat$Type;",
	"[Ljavax/sound/sampled/AudioFormat$Encoding;",
	"[Ljavax/sound/sampled/AudioFormat;",
	"[Ljavax/sound/sampled/Control;",
	"[Ljavax/sound/sampled/Line$Info;",
	"[Ljavax/sound/sampled/Line;",
	"[Ljavax/sound/sampled/Mixer$Info;",
	"java/awt/print/Pageable",
	"java/awt/print/Printable",
	"java/io/ByteArrayInputStream",
	"java/io/ByteArrayOutputStream",
	"java/io/Closeable",
	"java/io/File",
	"java/io/FileInputStream",
	"java/io/FileOutputStream",
	"java/io/IOException",
	"java/io/InputStream",
	"java/io/OutputStream",
	"java/io/Reader",
	"java/io/StringReader",
	"java/lang/ArrayIndexOutOfBoundsException",
	"java/lang/AutoCloseable",
	"java/lang/Boolean",
	"java/lang/Class",
	"java/lang/ClassCastException",
	"java/lang/Double",
	"java/lang/Exception",
	"java/lang/Float",
	"java/lang/IllegalArgumentException",
	"java/lang/IllegalStateException",
	"java/lang/IndexOutOfBoundsException",
	"java/lang/Integer",
	"java/lang/Long",
	"java/lang/NullPointerException",
	"java/lang/Object",
	"java/lang/RuntimeException",
	"java/lang/String",
	"java/lang/Throwable",
	"java/lang/UnsupportedOperationException",
	"java/net/URI",
	"java/net/URL",
	"java/security/BasicPermission",
	"java/util/ArrayList",
	"java/util/Date",
	"java/util/EventListener",
	"java/util/EventObject",
	"java/util/HashMap",
	"java/util/List",
	"java/util/Locale",
	"java/util/Map",
	"javax/print/Doc",
	"javax/print/DocFlavor",
	"javax/print/DocFlavor$BYTE_ARRAY",
	"javax/print/DocFlavor$CHAR_ARRAY",
	"javax/print/DocFlavor$INPUT_STREAM",
	"javax/print/DocFlavor$READER",
	"javax/print/DocFlavor$SERVICE_FORMATTED",
	"javax/print/DocFlavor$STRING",
	"javax/print/DocFlavor$URL",
	"javax/print/DocPrintJob",
	"javax/print/MultiDoc",
	"javax/print/MultiDocPrintJob",
	"javax/print/MultiDocPrintService",
	"javax/print/PrintException",
	"javax/print/PrintService",
	"javax/print/PrintServiceLookup",
	"javax/print/ServiceUIFactory",
	"javax/print/SimpleDoc",
	"javax/print/StreamPrintService",
	"javax/print/StreamPrintServiceFactory",
	"javax/print/attribute/Attribute",
	"javax/print/attribute/AttributeSet",
	"javax/print/attribute/DateTimeSyntax",
	"javax/print/attribute/DocAttribute",
	"javax/print/attribute/DocAttributeSet",
	"javax/print/attribute/EnumSyntax",
	"javax/print/attribute/HashAttributeSet",
	"javax/print/attribute/HashDocAttributeSet",
	"javax/print/attribute/HashPrintJobAttributeSet",
	"javax/print/attribute/HashPrintRequestAttributeSet",
	"javax/print/attribute/HashPrintServiceAttributeSet",
	"javax/print/attribute/IntegerSyntax",
	"javax/print/attribute/PrintJobAttribute",
	"javax/print/attribute/PrintJobAttributeSet",
	"javax/print/attribute/PrintRequestAttribute",
	"javax/print/attribute/PrintRequestAttributeSet",
	"javax/print/attribute/PrintServiceAttribute",
	"javax/print/attribute/PrintServiceAttributeSet",
	"javax/print/attribute/Size2DSyntax",
	"javax/print/attribute/SupportedValuesAttribute",
	"javax/print/attribute/TextSyntax",
	"javax/print/attribute/URISyntax",
	"javax/print/attribute/standard/Chromaticity",
	"javax/print/attribute/standard/ColorSupported",
	"javax/print/attribute/standard/Copies",
	"javax/print/attribute/standard/DateTimeAtCompleted",
	"javax/print/attribute/standard/DateTimeAtCreation",
	"javax/print/attribute/standard/DateTimeAtProcessing",
	"javax/print/attribute/standard/Destination",
	"javax/print/attribute/standard/DocumentName",
	"javax/print/attribute/standard/Finishings",
	"javax/print/attribute/standard/JobImpressions",
	"javax/print/attribute/standard/JobImpressionsCompleted",
	"javax/print/attribute/standard/JobMediaSheets",
	"javax/print/attribute/standard/JobName",
	"javax/print/attribute/standard/JobOriginatingUserName",
	"javax/print/attribute/standard/JobPriority",
	"javax/print/attribute/standard/JobState",
	"javax/print/attribute/standard/JobStateReason",
	"javax/print/attribute/standard/Media",
	"javax/print/attribute/standard/MediaSize",
	"javax/print/attribute/standard/MediaSize$ISO",
	"javax/print/attribute/standard/MediaSize$JIS",
	"javax/print/attribute/standard/MediaSize$NA",
	"javax/print/attribute/standard/MediaSize$Other",
	"javax/print/attribute/standard/MediaSizeName",
	"javax/print/attribute/standard/MediaTray",
	"javax/print/attribute/standard/NumberOfDocuments",
	"javax/print/attribute/standard/NumberOfInterveningJobs",
	"javax/print/attribute/standard/OrientationRequested",
	"javax/print/attribute/standard/OutputDeviceAssigned",
	"javax/print/attribute/standard/PrintQuality",
	"javax/print/attribute/standard/PrinterInfo",
	"javax/print/attribute/standard/PrinterIsAcceptingJobs",
	"javax/print/attribute/standard/PrinterLocation",
	"javax/print/attribute/standard/PrinterName",
	"javax/print/attribute/standard/PrinterState",
	"javax/print/attribute/standard/PrinterStateReason",
	"javax/print/attribute/standard/QueuedJobCount",
	"javax/print/attribute/standard/RequestingUserName",
	"javax/print/attribute/standard/SheetCollate",
	"javax/print/attribute/standard/Sides",
	"javax/print/event/PrintEvent",
	"javax/print/event/PrintJobAttributeEvent",
	"javax/print/event/PrintJobAttributeListener",
	"javax/print/event/PrintJobEvent",
	"javax/print/event/PrintJobListener",
	"javax/print/event/PrintServiceAttributeEvent",
	"javax/print/event/PrintServiceAttributeListener",
	"javax/sound/midi/ControllerEventListener",
	"javax/sound/midi/Instrument",
	"javax/sound/midi/InvalidMidiDataException",
	"javax/sound/midi/MetaEventListener",
	"javax/sound/midi/MetaMessage",
	"javax/sound/midi/MidiChannel",
	"javax/sound/midi/MidiDevice",
	"javax/sound/midi/MidiDevice$Info",
	"javax/sound/midi/MidiDeviceReceiver",
	"javax/sound/midi/MidiDeviceTransmitter",
	"javax/sound/midi/MidiEvent",
	"javax/sound/midi/MidiFileFormat",
	"javax/sound/midi/MidiMessage",
	"javax/sound/midi/MidiSystem",
	"javax/sound/midi/MidiUnavailableException",
	"javax/sound/midi/Patch",
	"javax/sound/midi/Receiver",
	"javax/sound/midi/Sequence",
	"javax/sound/midi/Sequencer",
	"javax/sound/midi/Sequencer$SyncMode",
	"javax/sound/midi/ShortMessage",
	"javax/sound/midi/Soundbank",
	"javax/sound/midi/SoundbankResource",
	"javax/sound/midi/Synthesizer",
	"javax/sound/midi/SysexMessage",
	"javax/sound/midi/Track",
	"javax/sound/midi/Transmitter",
	"javax/sound/midi/VoiceStatus",
	"javax/sound/sampled/AudioFileFormat",
	"javax/sound/sampled/AudioFileFormat$Type",
	"javax/sound/sampled/AudioFormat",
	"javax/sound/sampled/AudioFormat$Encoding",
	"javax/sound/sampled/AudioInputStream",
	"javax/sound/sampled/AudioPermission",
	"javax/sound/sampled/AudioSystem",
	"javax/sound/sampled/BooleanControl",
	"javax/sound/sampled/BooleanControl$Type",
	"javax/sound/sampled/Clip",
	"javax/sound/sampled/CompoundControl",
	"javax/sound/sampled/CompoundControl$Type",
	"javax/sound/sampled/Control",
	"javax/sound/sampled/Control$Type",
	"javax/sound/sampled/DataLine",
	"javax/sound/sampled/DataLine$Info",
	"javax/sound/sampled/EnumControl",
	"javax/sound/sampled/EnumControl$Type",
	"javax/sound/sampled/FloatControl",
	"javax/sound/sampled/FloatControl$Type",
	"javax/sound/sampled/Line",
	"javax/sound/sampled/Line$Info",
	"javax/sound/sampled/LineEvent",
	"javax/sound/sampled/LineEvent$Type",
	"javax/sound/sampled/LineListener",
	"javax/sound/sampled/LineUnavailableException",
	"javax/sound/sampled/Mixer",
	"javax/sound/sampled/Mixer$Info",
	"javax/sound/sampled/SourceDataLine",
	"javax/sound/sampled/TargetDataLine",
	"javax/sound/sampled/UnsupportedAudioFileException",
	"jc/PSClip",
	"jc/PSDocPrintJob",
	"jc/PSInstrument",
	"jc/PSMidiChannel",
	"jc/PSMidiDevice",
	"jc/PSMixer",
	"jc/PSPrintService",
	"jc/PSReceiver",
	"jc/PSSequencer",
	"jc/PSSoundbank",
	"jc/PSSourceLine",
	"jc/PSStreamPrintService",
	"jc/PSStreamPrintServiceFactory",
	"jc/PSSynthesizer",
	"jc/PSTargetLine",
	"jc/PSTransmitter",
}

func init() {
	for name, def := range map[string]builtinDef{
		"javax/print/Doc":                                        {Name: "javax/print/Doc", Super: "java/lang/Object", Size: 16, IsIface: true},
		"javax/print/SimpleDoc":                                  {Name: "javax/print/SimpleDoc", Super: "java/lang/Object", Size: 16, IsIface: false},
		"javax/print/DocFlavor":                                  {Name: "javax/print/DocFlavor", Super: "java/lang/Object", Size: 16, IsIface: false},
		"javax/print/DocFlavor$STRING":                           {Name: "javax/print/DocFlavor$STRING", Super: "javax/print/DocFlavor", Size: 16, IsIface: false},
		"javax/print/DocFlavor$BYTE_ARRAY":                       {Name: "javax/print/DocFlavor$BYTE_ARRAY", Super: "javax/print/DocFlavor", Size: 16, IsIface: false},
		"javax/print/DocFlavor$INPUT_STREAM":                     {Name: "javax/print/DocFlavor$INPUT_STREAM", Super: "javax/print/DocFlavor", Size: 16, IsIface: false},
		"javax/print/DocFlavor$URL":                              {Name: "javax/print/DocFlavor$URL", Super: "javax/print/DocFlavor", Size: 16, IsIface: false},
		"javax/print/DocFlavor$CHAR_ARRAY":                       {Name: "javax/print/DocFlavor$CHAR_ARRAY", Super: "javax/print/DocFlavor", Size: 16, IsIface: false},
		"javax/print/DocFlavor$READER":                           {Name: "javax/print/DocFlavor$READER", Super: "javax/print/DocFlavor", Size: 16, IsIface: false},
		"javax/print/DocFlavor$SERVICE_FORMATTED":                {Name: "javax/print/DocFlavor$SERVICE_FORMATTED", Super: "javax/print/DocFlavor", Size: 16, IsIface: false},
		"javax/print/MultiDoc":                                   {Name: "javax/print/MultiDoc", Super: "java/lang/Object", Size: 16, IsIface: true},
		"javax/print/MultiDocPrintJob":                           {Name: "javax/print/MultiDocPrintJob", Super: "java/lang/Object", Size: 16, IsIface: true},
		"javax/print/MultiDocPrintService":                       {Name: "javax/print/MultiDocPrintService", Super: "java/lang/Object", Size: 16, IsIface: true},
		"javax/print/PrintService":                               {Name: "javax/print/PrintService", Super: "java/lang/Object", Size: 16, IsIface: true},
		"javax/print/DocPrintJob":                                {Name: "javax/print/DocPrintJob", Super: "java/lang/Object", Size: 16, IsIface: true},
		"javax/print/StreamPrintService":                         {Name: "javax/print/StreamPrintService", Super: "java/lang/Object", Size: 16, IsIface: false},
		"javax/print/StreamPrintServiceFactory":                  {Name: "javax/print/StreamPrintServiceFactory", Super: "java/lang/Object", Size: 16, IsIface: false},
		"javax/print/PrintServiceLookup":                         {Name: "javax/print/PrintServiceLookup", Super: "java/lang/Object", Size: 16, IsIface: false},
		"javax/print/ServiceUIFactory":                           {Name: "javax/print/ServiceUIFactory", Super: "java/lang/Object", Size: 16, IsIface: false},
		"javax/print/PrintException":                             {Name: "javax/print/PrintException", Super: "java/lang/Exception", Size: 48, IsIface: false},
		"jc/PSPrintService":                                      {Name: "jc/PSPrintService", Super: "java/lang/Object", Size: 16, IsIface: false},
		"jc/PSStreamPrintService":                                {Name: "jc/PSStreamPrintService", Super: "javax/print/StreamPrintService", Size: 16, IsIface: false},
		"jc/PSStreamPrintServiceFactory":                         {Name: "jc/PSStreamPrintServiceFactory", Super: "javax/print/StreamPrintServiceFactory", Size: 16, IsIface: false},
		"jc/PSDocPrintJob":                                       {Name: "jc/PSDocPrintJob", Super: "java/lang/Object", Size: 16, IsIface: false},
		"javax/print/attribute/Attribute":                        {Name: "javax/print/attribute/Attribute", Super: "java/lang/Object", Size: 16, IsIface: true},
		"javax/print/attribute/DocAttribute":                     {Name: "javax/print/attribute/DocAttribute", Super: "java/lang/Object", Size: 16, IsIface: true},
		"javax/print/attribute/PrintRequestAttribute":            {Name: "javax/print/attribute/PrintRequestAttribute", Super: "java/lang/Object", Size: 16, IsIface: true},
		"javax/print/attribute/PrintJobAttribute":                {Name: "javax/print/attribute/PrintJobAttribute", Super: "java/lang/Object", Size: 16, IsIface: true},
		"javax/print/attribute/PrintServiceAttribute":            {Name: "javax/print/attribute/PrintServiceAttribute", Super: "java/lang/Object", Size: 16, IsIface: true},
		"javax/print/attribute/SupportedValuesAttribute":         {Name: "javax/print/attribute/SupportedValuesAttribute", Super: "java/lang/Object", Size: 16, IsIface: true},
		"javax/print/attribute/AttributeSet":                     {Name: "javax/print/attribute/AttributeSet", Super: "java/lang/Object", Size: 16, IsIface: true},
		"javax/print/attribute/DocAttributeSet":                  {Name: "javax/print/attribute/DocAttributeSet", Super: "java/lang/Object", Size: 16, IsIface: true},
		"javax/print/attribute/PrintJobAttributeSet":             {Name: "javax/print/attribute/PrintJobAttributeSet", Super: "java/lang/Object", Size: 16, IsIface: true},
		"javax/print/attribute/PrintRequestAttributeSet":         {Name: "javax/print/attribute/PrintRequestAttributeSet", Super: "java/lang/Object", Size: 16, IsIface: true},
		"javax/print/attribute/PrintServiceAttributeSet":         {Name: "javax/print/attribute/PrintServiceAttributeSet", Super: "java/lang/Object", Size: 16, IsIface: true},
		"javax/print/attribute/HashAttributeSet":                 {Name: "javax/print/attribute/HashAttributeSet", Super: "java/lang/Object", Size: 16, IsIface: false},
		"javax/print/attribute/HashDocAttributeSet":              {Name: "javax/print/attribute/HashDocAttributeSet", Super: "javax/print/attribute/HashAttributeSet", Size: 16, IsIface: false},
		"javax/print/attribute/HashPrintJobAttributeSet":         {Name: "javax/print/attribute/HashPrintJobAttributeSet", Super: "javax/print/attribute/HashAttributeSet", Size: 16, IsIface: false},
		"javax/print/attribute/HashPrintRequestAttributeSet":     {Name: "javax/print/attribute/HashPrintRequestAttributeSet", Super: "javax/print/attribute/HashAttributeSet", Size: 16, IsIface: false},
		"javax/print/attribute/HashPrintServiceAttributeSet":     {Name: "javax/print/attribute/HashPrintServiceAttributeSet", Super: "javax/print/attribute/HashAttributeSet", Size: 16, IsIface: false},
		"javax/print/attribute/IntegerSyntax":                    {Name: "javax/print/attribute/IntegerSyntax", Super: "java/lang/Object", Size: 16, IsIface: false},
		"javax/print/attribute/TextSyntax":                       {Name: "javax/print/attribute/TextSyntax", Super: "java/lang/Object", Size: 24, IsIface: false},
		"javax/print/attribute/EnumSyntax":                       {Name: "javax/print/attribute/EnumSyntax", Super: "java/lang/Object", Size: 16, IsIface: false},
		"javax/print/attribute/Size2DSyntax":                     {Name: "javax/print/attribute/Size2DSyntax", Super: "java/lang/Object", Size: 32, IsIface: false},
		"javax/print/attribute/URISyntax":                        {Name: "javax/print/attribute/URISyntax", Super: "java/lang/Object", Size: 16, IsIface: false},
		"javax/print/attribute/DateTimeSyntax":                   {Name: "javax/print/attribute/DateTimeSyntax", Super: "java/lang/Object", Size: 16, IsIface: false},
		"javax/print/attribute/standard/Copies":                  {Name: "javax/print/attribute/standard/Copies", Super: "javax/print/attribute/IntegerSyntax", Size: 16, IsIface: false},
		"javax/print/attribute/standard/JobPriority":             {Name: "javax/print/attribute/standard/JobPriority", Super: "javax/print/attribute/IntegerSyntax", Size: 16, IsIface: false},
		"javax/print/attribute/standard/JobImpressions":          {Name: "javax/print/attribute/standard/JobImpressions", Super: "javax/print/attribute/IntegerSyntax", Size: 16, IsIface: false},
		"javax/print/attribute/standard/JobMediaSheets":          {Name: "javax/print/attribute/standard/JobMediaSheets", Super: "javax/print/attribute/IntegerSyntax", Size: 16, IsIface: false},
		"javax/print/attribute/standard/NumberOfDocuments":       {Name: "javax/print/attribute/standard/NumberOfDocuments", Super: "javax/print/attribute/IntegerSyntax", Size: 16, IsIface: false},
		"javax/print/attribute/standard/NumberOfInterveningJobs": {Name: "javax/print/attribute/standard/NumberOfInterveningJobs", Super: "javax/print/attribute/IntegerSyntax", Size: 16, IsIface: false},
		"javax/print/attribute/standard/QueuedJobCount":          {Name: "javax/print/attribute/standard/QueuedJobCount", Super: "javax/print/attribute/IntegerSyntax", Size: 16, IsIface: false},
		"javax/print/attribute/standard/JobImpressionsCompleted": {Name: "javax/print/attribute/standard/JobImpressionsCompleted", Super: "javax/print/attribute/IntegerSyntax", Size: 16, IsIface: false},
		"javax/print/attribute/standard/JobName":                 {Name: "javax/print/attribute/standard/JobName", Super: "javax/print/attribute/TextSyntax", Size: 24, IsIface: false},
		"javax/print/attribute/standard/DocumentName":            {Name: "javax/print/attribute/standard/DocumentName", Super: "javax/print/attribute/TextSyntax", Size: 24, IsIface: false},
		"javax/print/attribute/standard/RequestingUserName":      {Name: "javax/print/attribute/standard/RequestingUserName", Super: "javax/print/attribute/TextSyntax", Size: 24, IsIface: false},
		"javax/print/attribute/standard/PrinterName":             {Name: "javax/print/attribute/standard/PrinterName", Super: "javax/print/attribute/TextSyntax", Size: 24, IsIface: false},
		"javax/print/attribute/standard/PrinterInfo":             {Name: "javax/print/attribute/standard/PrinterInfo", Super: "javax/print/attribute/TextSyntax", Size: 24, IsIface: false},
		"javax/print/attribute/standard/PrinterLocation":         {Name: "javax/print/attribute/standard/PrinterLocation", Super: "javax/print/attribute/TextSyntax", Size: 24, IsIface: false},
		"javax/print/attribute/standard/JobOriginatingUserName":  {Name: "javax/print/attribute/standard/JobOriginatingUserName", Super: "javax/print/attribute/TextSyntax", Size: 24, IsIface: false},
		"javax/print/attribute/standard/OutputDeviceAssigned":    {Name: "javax/print/attribute/standard/OutputDeviceAssigned", Super: "javax/print/attribute/TextSyntax", Size: 24, IsIface: false},
		"javax/print/attribute/standard/DateTimeAtCreation":      {Name: "javax/print/attribute/standard/DateTimeAtCreation", Super: "javax/print/attribute/DateTimeSyntax", Size: 16, IsIface: false},
		"javax/print/attribute/standard/DateTimeAtCompleted":     {Name: "javax/print/attribute/standard/DateTimeAtCompleted", Super: "javax/print/attribute/DateTimeSyntax", Size: 16, IsIface: false},
		"javax/print/attribute/standard/DateTimeAtProcessing":    {Name: "javax/print/attribute/standard/DateTimeAtProcessing", Super: "javax/print/attribute/DateTimeSyntax", Size: 16, IsIface: false},
		"javax/print/attribute/standard/Media":                   {Name: "javax/print/attribute/standard/Media", Super: "javax/print/attribute/EnumSyntax", Size: 16, IsIface: false},
		"javax/print/attribute/standard/MediaSizeName":           {Name: "javax/print/attribute/standard/MediaSizeName", Super: "javax/print/attribute/standard/Media", Size: 16, IsIface: false},
		"javax/print/attribute/standard/MediaTray":               {Name: "javax/print/attribute/standard/MediaTray", Super: "javax/print/attribute/standard/Media", Size: 16, IsIface: false},
		"javax/print/attribute/standard/OrientationRequested":    {Name: "javax/print/attribute/standard/OrientationRequested", Super: "javax/print/attribute/EnumSyntax", Size: 16, IsIface: false},
		"javax/print/attribute/standard/Chromaticity":            {Name: "javax/print/attribute/standard/Chromaticity", Super: "javax/print/attribute/EnumSyntax", Size: 16, IsIface: false},
		"javax/print/attribute/standard/PrintQuality":            {Name: "javax/print/attribute/standard/PrintQuality", Super: "javax/print/attribute/EnumSyntax", Size: 16, IsIface: false},
		"javax/print/attribute/standard/Sides":                   {Name: "javax/print/attribute/standard/Sides", Super: "javax/print/attribute/EnumSyntax", Size: 16, IsIface: false},
		"javax/print/attribute/standard/Finishings":              {Name: "javax/print/attribute/standard/Finishings", Super: "javax/print/attribute/EnumSyntax", Size: 16, IsIface: false},
		"javax/print/attribute/standard/SheetCollate":            {Name: "javax/print/attribute/standard/SheetCollate", Super: "javax/print/attribute/EnumSyntax", Size: 16, IsIface: false},
		"javax/print/attribute/standard/PrinterState":            {Name: "javax/print/attribute/standard/PrinterState", Super: "javax/print/attribute/EnumSyntax", Size: 16, IsIface: false},
		"javax/print/attribute/standard/PrinterIsAcceptingJobs":  {Name: "javax/print/attribute/standard/PrinterIsAcceptingJobs", Super: "javax/print/attribute/EnumSyntax", Size: 16, IsIface: false},
		"javax/print/attribute/standard/ColorSupported":          {Name: "javax/print/attribute/standard/ColorSupported", Super: "javax/print/attribute/EnumSyntax", Size: 16, IsIface: false},
		"javax/print/attribute/standard/JobState":                {Name: "javax/print/attribute/standard/JobState", Super: "javax/print/attribute/EnumSyntax", Size: 16, IsIface: false},
		"javax/print/attribute/standard/PrinterStateReason":      {Name: "javax/print/attribute/standard/PrinterStateReason", Super: "javax/print/attribute/EnumSyntax", Size: 16, IsIface: false},
		"javax/print/attribute/standard/JobStateReason":          {Name: "javax/print/attribute/standard/JobStateReason", Super: "javax/print/attribute/EnumSyntax", Size: 16, IsIface: false},
		"javax/print/attribute/standard/Destination":             {Name: "javax/print/attribute/standard/Destination", Super: "javax/print/attribute/URISyntax", Size: 16, IsIface: false},
		"javax/print/attribute/standard/MediaSize":               {Name: "javax/print/attribute/standard/MediaSize", Super: "javax/print/attribute/Size2DSyntax", Size: 32, IsIface: false},
		"javax/print/attribute/standard/MediaSize$ISO":           {Name: "javax/print/attribute/standard/MediaSize$ISO", Super: "java/lang/Object", Size: 8, IsIface: false},
		"javax/print/attribute/standard/MediaSize$NA":            {Name: "javax/print/attribute/standard/MediaSize$NA", Super: "java/lang/Object", Size: 8, IsIface: false},
		"javax/print/attribute/standard/MediaSize$JIS":           {Name: "javax/print/attribute/standard/MediaSize$JIS", Super: "java/lang/Object", Size: 8, IsIface: false},
		"javax/print/attribute/standard/MediaSize$Other":         {Name: "javax/print/attribute/standard/MediaSize$Other", Super: "java/lang/Object", Size: 8, IsIface: false},
		"javax/print/event/PrintEvent":                           {Name: "javax/print/event/PrintEvent", Super: "java/util/EventObject", Size: 24, IsIface: false},
		"javax/print/event/PrintJobEvent":                        {Name: "javax/print/event/PrintJobEvent", Super: "javax/print/event/PrintEvent", Size: 32, IsIface: false},
		"javax/print/event/PrintJobAttributeEvent":               {Name: "javax/print/event/PrintJobAttributeEvent", Super: "javax/print/event/PrintEvent", Size: 32, IsIface: false},
		"javax/print/event/PrintServiceAttributeEvent":           {Name: "javax/print/event/PrintServiceAttributeEvent", Super: "javax/print/event/PrintEvent", Size: 32, IsIface: false},
		"javax/print/event/PrintJobListener":                     {Name: "javax/print/event/PrintJobListener", Super: "java/lang/Object", Size: 16, IsIface: true},
		"javax/print/event/PrintJobAttributeListener":            {Name: "javax/print/event/PrintJobAttributeListener", Super: "java/lang/Object", Size: 16, IsIface: true},
		"javax/print/event/PrintServiceAttributeListener":        {Name: "javax/print/event/PrintServiceAttributeListener", Super: "java/lang/Object", Size: 16, IsIface: true},
		"javax/sound/sampled/AudioFormat":                        {Name: "javax/sound/sampled/AudioFormat", Super: "java/lang/Object", Size: 16, IsIface: false},
		"javax/sound/sampled/AudioFormat$Encoding":               {Name: "javax/sound/sampled/AudioFormat$Encoding", Super: "java/lang/Object", Size: 16, IsIface: false},
		"javax/sound/sampled/AudioInputStream":                   {Name: "javax/sound/sampled/AudioInputStream", Super: "java/io/InputStream", Size: 16, IsIface: false},
		"javax/sound/sampled/AudioSystem":                        {Name: "javax/sound/sampled/AudioSystem", Super: "java/lang/Object", Size: 8, IsIface: false},
		"javax/sound/sampled/AudioFileFormat":                    {Name: "javax/sound/sampled/AudioFileFormat", Super: "java/lang/Object", Size: 16, IsIface: false},
		"javax/sound/sampled/AudioFileFormat$Type":               {Name: "javax/sound/sampled/AudioFileFormat$Type", Super: "java/lang/Object", Size: 16, IsIface: false},
		"javax/sound/sampled/UnsupportedAudioFileException":      {Name: "javax/sound/sampled/UnsupportedAudioFileException", Super: "java/lang/Exception", Size: 24, IsIface: false},
		"javax/sound/sampled/LineUnavailableException":           {Name: "javax/sound/sampled/LineUnavailableException", Super: "java/lang/Exception", Size: 24, IsIface: false},
		"javax/sound/sampled/AudioPermission":                    {Name: "javax/sound/sampled/AudioPermission", Super: "java/security/BasicPermission", Size: 16, IsIface: false},
		"javax/sound/sampled/Line":                               {Name: "javax/sound/sampled/Line", Super: "java/lang/Object", Size: 16, IsIface: true},
		"javax/sound/sampled/DataLine":                           {Name: "javax/sound/sampled/DataLine", Super: "java/lang/Object", Size: 16, IsIface: true},
		"javax/sound/sampled/SourceDataLine":                     {Name: "javax/sound/sampled/SourceDataLine", Super: "java/lang/Object", Size: 16, IsIface: true},
		"javax/sound/sampled/TargetDataLine":                     {Name: "javax/sound/sampled/TargetDataLine", Super: "java/lang/Object", Size: 16, IsIface: true},
		"javax/sound/sampled/Clip":                               {Name: "javax/sound/sampled/Clip", Super: "java/lang/Object", Size: 16, IsIface: true},
		"javax/sound/sampled/Mixer":                              {Name: "javax/sound/sampled/Mixer", Super: "java/lang/Object", Size: 16, IsIface: true},
		"javax/sound/sampled/Line$Info":                          {Name: "javax/sound/sampled/Line$Info", Super: "java/lang/Object", Size: 16, IsIface: false},
		"javax/sound/sampled/DataLine$Info":                      {Name: "javax/sound/sampled/DataLine$Info", Super: "javax/sound/sampled/Line$Info", Size: 32, IsIface: false},
		"javax/sound/sampled/Mixer$Info":                         {Name: "javax/sound/sampled/Mixer$Info", Super: "java/lang/Object", Size: 16, IsIface: false},
		"javax/sound/sampled/LineEvent":                          {Name: "javax/sound/sampled/LineEvent", Super: "java/util/EventObject", Size: 32, IsIface: false},
		"javax/sound/sampled/LineEvent$Type":                     {Name: "javax/sound/sampled/LineEvent$Type", Super: "java/lang/Object", Size: 16, IsIface: false},
		"javax/sound/sampled/LineListener":                       {Name: "javax/sound/sampled/LineListener", Super: "java/lang/Object", Size: 16, IsIface: true},
		"javax/sound/sampled/Control":                            {Name: "javax/sound/sampled/Control", Super: "java/lang/Object", Size: 16, IsIface: false},
		"javax/sound/sampled/Control$Type":                       {Name: "javax/sound/sampled/Control$Type", Super: "java/lang/Object", Size: 16, IsIface: false},
		"javax/sound/sampled/BooleanControl":                     {Name: "javax/sound/sampled/BooleanControl", Super: "javax/sound/sampled/Control", Size: 16, IsIface: false},
		"javax/sound/sampled/BooleanControl$Type":                {Name: "javax/sound/sampled/BooleanControl$Type", Super: "javax/sound/sampled/Control$Type", Size: 16, IsIface: false},
		"javax/sound/sampled/FloatControl":                       {Name: "javax/sound/sampled/FloatControl", Super: "javax/sound/sampled/Control", Size: 16, IsIface: false},
		"javax/sound/sampled/FloatControl$Type":                  {Name: "javax/sound/sampled/FloatControl$Type", Super: "javax/sound/sampled/Control$Type", Size: 16, IsIface: false},
		"javax/sound/sampled/EnumControl":                        {Name: "javax/sound/sampled/EnumControl", Super: "javax/sound/sampled/Control", Size: 16, IsIface: false},
		"javax/sound/sampled/EnumControl$Type":                   {Name: "javax/sound/sampled/EnumControl$Type", Super: "javax/sound/sampled/Control$Type", Size: 16, IsIface: false},
		"javax/sound/sampled/CompoundControl":                    {Name: "javax/sound/sampled/CompoundControl", Super: "javax/sound/sampled/Control", Size: 16, IsIface: false},
		"javax/sound/sampled/CompoundControl$Type":               {Name: "javax/sound/sampled/CompoundControl$Type", Super: "javax/sound/sampled/Control$Type", Size: 16, IsIface: false},
		"jc/PSMixer":                                {Name: "jc/PSMixer", Super: "java/lang/Object", Size: 16, IsIface: false},
		"jc/PSSourceLine":                           {Name: "jc/PSSourceLine", Super: "java/lang/Object", Size: 16, IsIface: false},
		"jc/PSTargetLine":                           {Name: "jc/PSTargetLine", Super: "java/lang/Object", Size: 16, IsIface: false},
		"jc/PSClip":                                 {Name: "jc/PSClip", Super: "java/lang/Object", Size: 16, IsIface: false},
		"javax/sound/midi/MidiMessage":              {Name: "javax/sound/midi/MidiMessage", Super: "java/lang/Object", Size: 16, IsIface: false},
		"javax/sound/midi/ShortMessage":             {Name: "javax/sound/midi/ShortMessage", Super: "javax/sound/midi/MidiMessage", Size: 16, IsIface: false},
		"javax/sound/midi/MetaMessage":              {Name: "javax/sound/midi/MetaMessage", Super: "javax/sound/midi/MidiMessage", Size: 16, IsIface: false},
		"javax/sound/midi/SysexMessage":             {Name: "javax/sound/midi/SysexMessage", Super: "javax/sound/midi/MidiMessage", Size: 16, IsIface: false},
		"javax/sound/midi/MidiEvent":                {Name: "javax/sound/midi/MidiEvent", Super: "java/lang/Object", Size: 24, IsIface: false},
		"javax/sound/midi/Track":                    {Name: "javax/sound/midi/Track", Super: "java/lang/Object", Size: 16, IsIface: false},
		"javax/sound/midi/Sequence":                 {Name: "javax/sound/midi/Sequence", Super: "java/lang/Object", Size: 16, IsIface: false},
		"javax/sound/midi/MidiFileFormat":           {Name: "javax/sound/midi/MidiFileFormat", Super: "java/lang/Object", Size: 16, IsIface: false},
		"javax/sound/midi/MidiSystem":               {Name: "javax/sound/midi/MidiSystem", Super: "java/lang/Object", Size: 8, IsIface: false},
		"javax/sound/midi/InvalidMidiDataException": {Name: "javax/sound/midi/InvalidMidiDataException", Super: "java/lang/Exception", Size: 24, IsIface: false},
		"javax/sound/midi/MidiUnavailableException": {Name: "javax/sound/midi/MidiUnavailableException", Super: "java/lang/Exception", Size: 24, IsIface: false},
		"javax/sound/midi/MidiDevice":               {Name: "javax/sound/midi/MidiDevice", Super: "java/lang/Object", Size: 16, IsIface: true},
		"javax/sound/midi/MidiDevice$Info":          {Name: "javax/sound/midi/MidiDevice$Info", Super: "java/lang/Object", Size: 16, IsIface: false},
		"javax/sound/midi/Sequencer":                {Name: "javax/sound/midi/Sequencer", Super: "java/lang/Object", Size: 16, IsIface: true},
		"javax/sound/midi/Sequencer$SyncMode":       {Name: "javax/sound/midi/Sequencer$SyncMode", Super: "java/lang/Object", Size: 16, IsIface: false},
		"javax/sound/midi/Synthesizer":              {Name: "javax/sound/midi/Synthesizer", Super: "java/lang/Object", Size: 16, IsIface: true},
		"javax/sound/midi/Receiver":                 {Name: "javax/sound/midi/Receiver", Super: "java/lang/Object", Size: 16, IsIface: true},
		"javax/sound/midi/Transmitter":              {Name: "javax/sound/midi/Transmitter", Super: "java/lang/Object", Size: 16, IsIface: true},
		"javax/sound/midi/MidiDeviceReceiver":       {Name: "javax/sound/midi/MidiDeviceReceiver", Super: "java/lang/Object", Size: 16, IsIface: true},
		"javax/sound/midi/MidiDeviceTransmitter":    {Name: "javax/sound/midi/MidiDeviceTransmitter", Super: "java/lang/Object", Size: 16, IsIface: true},
		"javax/sound/midi/MidiChannel":              {Name: "javax/sound/midi/MidiChannel", Super: "java/lang/Object", Size: 16, IsIface: true},
		"javax/sound/midi/VoiceStatus":              {Name: "javax/sound/midi/VoiceStatus", Super: "java/lang/Object", Size: 64, IsIface: false, Fields: map[string]int{"activeZ": 8, "channelI": 16, "bankI": 24, "programI": 32, "noteI": 40, "volumeI": 48}},
		"javax/sound/midi/MetaEventListener":        {Name: "javax/sound/midi/MetaEventListener", Super: "java/lang/Object", Size: 16, IsIface: true},
		"javax/sound/midi/ControllerEventListener":  {Name: "javax/sound/midi/ControllerEventListener", Super: "java/lang/Object", Size: 16, IsIface: true},
		"javax/sound/midi/Patch":                    {Name: "javax/sound/midi/Patch", Super: "java/lang/Object", Size: 16, IsIface: false},
		"javax/sound/midi/SoundbankResource":        {Name: "javax/sound/midi/SoundbankResource", Super: "java/lang/Object", Size: 24, IsIface: false},
		"javax/sound/midi/Instrument":               {Name: "javax/sound/midi/Instrument", Super: "javax/sound/midi/SoundbankResource", Size: 32, IsIface: false},
		"javax/sound/midi/Soundbank":                {Name: "javax/sound/midi/Soundbank", Super: "java/lang/Object", Size: 16, IsIface: true},
		"jc/PSSequencer":                            {Name: "jc/PSSequencer", Super: "java/lang/Object", Size: 16, IsIface: false},
		"jc/PSSynthesizer":                          {Name: "jc/PSSynthesizer", Super: "java/lang/Object", Size: 16, IsIface: false},
		"jc/PSReceiver":                             {Name: "jc/PSReceiver", Super: "java/lang/Object", Size: 16, IsIface: false},
		"jc/PSTransmitter":                          {Name: "jc/PSTransmitter", Super: "java/lang/Object", Size: 16, IsIface: false},
		"jc/PSMidiDevice":                           {Name: "jc/PSMidiDevice", Super: "java/lang/Object", Size: 16, IsIface: false},
		"jc/PSSoundbank":                            {Name: "jc/PSSoundbank", Super: "java/lang/Object", Size: 16, IsIface: false},
		"jc/PSInstrument":                           {Name: "jc/PSInstrument", Super: "java/lang/Object", Size: 16, IsIface: false},
		"jc/PSMidiChannel":                          {Name: "jc/PSMidiChannel", Super: "java/lang/Object", Size: 16, IsIface: false},
	} {
		builtinDefs[name] = def
	}
	for name, list := range map[string][]string{
		"javax/print/Doc":                                        {"java/lang/Object"},
		"javax/print/MultiDoc":                                   {"java/lang/Object"},
		"javax/print/MultiDocPrintJob":                           {"javax/print/DocPrintJob"},
		"javax/print/MultiDocPrintService":                       {"javax/print/PrintService"},
		"javax/print/PrintService":                               {"java/lang/Object"},
		"javax/print/DocPrintJob":                                {"java/lang/Object"},
		"javax/print/StreamPrintService":                         {"javax/print/PrintService"},
		"jc/PSPrintService":                                      {"javax/print/PrintService"},
		"jc/PSStreamPrintService":                                {"javax/print/StreamPrintService"},
		"javax/print/attribute/DocAttribute":                     {"javax/print/attribute/Attribute"},
		"javax/print/attribute/PrintRequestAttribute":            {"javax/print/attribute/Attribute"},
		"javax/print/attribute/PrintJobAttribute":                {"javax/print/attribute/Attribute"},
		"javax/print/attribute/PrintServiceAttribute":            {"javax/print/attribute/Attribute"},
		"javax/print/attribute/SupportedValuesAttribute":         {"javax/print/attribute/Attribute"},
		"javax/print/attribute/DocAttributeSet":                  {"javax/print/attribute/AttributeSet"},
		"javax/print/attribute/PrintJobAttributeSet":             {"javax/print/attribute/AttributeSet"},
		"javax/print/attribute/PrintRequestAttributeSet":         {"javax/print/attribute/AttributeSet"},
		"javax/print/attribute/PrintServiceAttributeSet":         {"javax/print/attribute/AttributeSet"},
		"javax/print/attribute/HashAttributeSet":                 {"javax/print/attribute/AttributeSet", "java/io/Serializable"},
		"javax/print/attribute/HashDocAttributeSet":              {"javax/print/attribute/DocAttributeSet", "java/io/Serializable"},
		"javax/print/attribute/HashPrintJobAttributeSet":         {"javax/print/attribute/PrintJobAttributeSet", "java/io/Serializable"},
		"javax/print/attribute/HashPrintRequestAttributeSet":     {"javax/print/attribute/PrintRequestAttributeSet", "java/io/Serializable"},
		"javax/print/attribute/HashPrintServiceAttributeSet":     {"javax/print/attribute/PrintServiceAttributeSet", "java/io/Serializable"},
		"javax/print/attribute/standard/Copies":                  {"javax/print/attribute/PrintRequestAttribute", "javax/print/attribute/PrintJobAttribute"},
		"javax/print/attribute/standard/OrientationRequested":    {"javax/print/attribute/DocAttribute", "javax/print/attribute/PrintRequestAttribute", "javax/print/attribute/PrintJobAttribute"},
		"javax/print/attribute/standard/Chromaticity":            {"javax/print/attribute/DocAttribute", "javax/print/attribute/PrintRequestAttribute", "javax/print/attribute/PrintJobAttribute"},
		"javax/print/attribute/standard/PrintQuality":            {"javax/print/attribute/DocAttribute", "javax/print/attribute/PrintRequestAttribute", "javax/print/attribute/PrintJobAttribute"},
		"javax/print/attribute/standard/Sides":                   {"javax/print/attribute/DocAttribute", "javax/print/attribute/PrintRequestAttribute", "javax/print/attribute/PrintJobAttribute"},
		"javax/print/attribute/standard/Finishings":              {"javax/print/attribute/DocAttribute", "javax/print/attribute/PrintRequestAttribute", "javax/print/attribute/PrintJobAttribute"},
		"javax/print/attribute/standard/SheetCollate":            {"javax/print/attribute/DocAttribute", "javax/print/attribute/PrintRequestAttribute", "javax/print/attribute/PrintJobAttribute"},
		"javax/print/attribute/standard/Media":                   {"javax/print/attribute/DocAttribute", "javax/print/attribute/PrintRequestAttribute", "javax/print/attribute/PrintJobAttribute"},
		"javax/print/attribute/standard/MediaSizeName":           {"javax/print/attribute/standard/Media"},
		"javax/print/attribute/standard/MediaTray":               {"javax/print/attribute/standard/Media"},
		"javax/print/attribute/standard/JobName":                 {"javax/print/attribute/PrintRequestAttribute", "javax/print/attribute/PrintJobAttribute"},
		"javax/print/attribute/standard/DocumentName":            {"javax/print/attribute/DocAttribute"},
		"javax/print/attribute/standard/RequestingUserName":      {"javax/print/attribute/PrintRequestAttribute"},
		"javax/print/attribute/standard/Destination":             {"javax/print/attribute/PrintJobAttribute", "javax/print/attribute/PrintRequestAttribute"},
		"javax/print/attribute/standard/PrinterName":             {"javax/print/attribute/PrintServiceAttribute"},
		"javax/print/attribute/standard/PrinterInfo":             {"javax/print/attribute/PrintServiceAttribute"},
		"javax/print/attribute/standard/PrinterLocation":         {"javax/print/attribute/PrintServiceAttribute"},
		"javax/print/attribute/standard/PrinterState":            {"javax/print/attribute/PrintServiceAttribute"},
		"javax/print/attribute/standard/PrinterIsAcceptingJobs":  {"javax/print/attribute/PrintServiceAttribute"},
		"javax/print/attribute/standard/ColorSupported":          {"javax/print/attribute/PrintServiceAttribute"},
		"javax/print/attribute/standard/QueuedJobCount":          {"javax/print/attribute/PrintServiceAttribute"},
		"javax/print/attribute/standard/JobOriginatingUserName":  {"javax/print/attribute/PrintJobAttribute"},
		"javax/print/attribute/standard/JobState":                {"javax/print/attribute/PrintJobAttribute"},
		"javax/print/attribute/standard/OutputDeviceAssigned":    {"javax/print/attribute/PrintJobAttribute"},
		"javax/print/attribute/standard/DateTimeAtCreation":      {"javax/print/attribute/PrintJobAttribute"},
		"javax/print/attribute/standard/DateTimeAtCompleted":     {"javax/print/attribute/PrintJobAttribute"},
		"javax/print/attribute/standard/DateTimeAtProcessing":    {"javax/print/attribute/PrintJobAttribute"},
		"javax/print/attribute/standard/NumberOfDocuments":       {"javax/print/attribute/PrintJobAttribute"},
		"javax/print/attribute/standard/NumberOfInterveningJobs": {"javax/print/attribute/PrintJobAttribute"},
		"javax/print/attribute/standard/JobImpressionsCompleted": {"javax/print/attribute/PrintJobAttribute"},
		"javax/print/attribute/standard/JobPriority":             {"javax/print/attribute/PrintRequestAttribute", "javax/print/attribute/PrintJobAttribute"},
		"javax/print/attribute/standard/JobImpressions":          {"javax/print/attribute/PrintRequestAttribute", "javax/print/attribute/PrintJobAttribute"},
		"javax/print/attribute/standard/JobMediaSheets":          {"javax/print/attribute/PrintRequestAttribute", "javax/print/attribute/PrintJobAttribute"},
		"javax/print/attribute/standard/MediaSize":               {"javax/print/attribute/Attribute"},
		"javax/print/attribute/standard/MediaSize$ISO":           {"java/lang/Object"},
		"javax/print/attribute/standard/MediaSize$NA":            {"java/lang/Object"},
		"javax/print/attribute/standard/MediaSize$JIS":           {"java/lang/Object"},
		"javax/print/attribute/standard/MediaSize$Other":         {"java/lang/Object"},
		"javax/print/event/PrintJobListener":                     {"java/util/EventListener"},
		"javax/print/event/PrintJobAttributeListener":            {"java/lang/Object"},
		"javax/print/event/PrintServiceAttributeListener":        {"java/lang/Object"},
		"javax/sound/sampled/Line":                               {"java/lang/AutoCloseable"},
		"javax/sound/sampled/DataLine":                           {"javax/sound/sampled/Line"},
		"javax/sound/sampled/SourceDataLine":                     {"javax/sound/sampled/DataLine"},
		"javax/sound/sampled/TargetDataLine":                     {"javax/sound/sampled/DataLine"},
		"javax/sound/sampled/Clip":                               {"javax/sound/sampled/DataLine"},
		"javax/sound/sampled/Mixer":                              {"javax/sound/sampled/Line"},
		"javax/sound/sampled/LineListener":                       {"java/util/EventListener"},
		"jc/PSSourceLine":                                        {"javax/sound/sampled/SourceDataLine"},
		"jc/PSTargetLine":                                        {"javax/sound/sampled/TargetDataLine"},
		"jc/PSClip":                                              {"javax/sound/sampled/Clip"},
		"jc/PSMixer":                                             {"javax/sound/sampled/Mixer"},
		"javax/sound/midi/MidiDevice":                            {"java/lang/AutoCloseable"},
		"javax/sound/midi/Sequencer":                             {"javax/sound/midi/MidiDevice"},
		"javax/sound/midi/Synthesizer":                           {"javax/sound/midi/MidiDevice"},
		"javax/sound/midi/Receiver":                              {"java/lang/AutoCloseable"},
		"javax/sound/midi/Transmitter":                           {"java/lang/AutoCloseable"},
		"javax/sound/midi/MidiDeviceReceiver":                    {"javax/sound/midi/Receiver"},
		"javax/sound/midi/MidiDeviceTransmitter":                 {"javax/sound/midi/Transmitter"},
		"javax/sound/midi/MetaEventListener":                     {"java/util/EventListener"},
		"javax/sound/midi/ControllerEventListener":               {"java/util/EventListener"},
		"jc/PSSequencer":                                         {"javax/sound/midi/Sequencer"},
		"jc/PSSynthesizer":                                       {"javax/sound/midi/Synthesizer"},
		"jc/PSReceiver":                                          {"javax/sound/midi/MidiDeviceReceiver"},
		"jc/PSTransmitter":                                       {"javax/sound/midi/MidiDeviceTransmitter"},
		"jc/PSMidiDevice":                                        {"javax/sound/midi/MidiDevice"},
		"jc/PSSoundbank":                                         {"javax/sound/midi/Soundbank"},
		"jc/PSMidiChannel":                                       {"javax/sound/midi/MidiChannel"},
		"jc/PSInstrument":                                        {"javax/sound/midi/Instrument"},
	} {
		builtinIfaces[name] = list
	}
	for name, ms := range map[string][][2]string{
		"javax/print/Doc":                                 {{"getDocFlavor", "()Ljavax/print/DocFlavor;"}, {"getPrintData", "()Ljava/lang/Object;"}, {"getAttributes", "()Ljavax/print/attribute/DocAttributeSet;"}, {"getReaderForText", "()Ljava/io/Reader;"}, {"getStreamForBytes", "()Ljava/io/InputStream;"}},
		"javax/print/MultiDoc":                            {{"getDoc", "()Ljavax/print/Doc;"}, {"next", "()Ljavax/print/MultiDoc;"}},
		"javax/print/MultiDocPrintJob":                    {{"print", "(Ljavax/print/MultiDoc;Ljavax/print/attribute/PrintRequestAttributeSet;)V"}},
		"javax/print/PrintService":                        {{"getName", "()Ljava/lang/String;"}, {"createPrintJob", "()Ljavax/print/DocPrintJob;"}, {"addPrintServiceAttributeListener", "(Ljavax/print/event/PrintServiceAttributeListener;)V"}, {"removePrintServiceAttributeListener", "(Ljavax/print/event/PrintServiceAttributeListener;)V"}, {"getAttributes", "()Ljavax/print/attribute/PrintServiceAttributeSet;"}, {"getAttribute", "(Ljava/lang/Class;)Ljavax/print/attribute/PrintServiceAttribute;"}, {"getSupportedDocFlavors", "()[Ljavax/print/DocFlavor;"}, {"isDocFlavorSupported", "(Ljavax/print/DocFlavor;)Z"}, {"getSupportedAttributeCategories", "()[Ljava/lang/Class;"}, {"isAttributeCategorySupported", "(Ljava/lang/Class;)Z"}, {"getDefaultAttributeValue", "(Ljava/lang/Class;)Ljava/lang/Object;"}, {"getSupportedAttributeValues", "(Ljava/lang/Class;Ljavax/print/DocFlavor;Ljavax/print/attribute/AttributeSet;)Ljava/lang/Object;"}, {"isAttributeValueSupported", "(Ljavax/print/attribute/Attribute;Ljavax/print/DocFlavor;Ljavax/print/attribute/AttributeSet;)Z"}, {"getUnsupportedAttributes", "(Ljavax/print/DocFlavor;Ljavax/print/attribute/AttributeSet;)Ljavax/print/attribute/AttributeSet;"}, {"getServiceUIFactory", "()Ljavax/print/ServiceUIFactory;"}, {"equals", "(Ljava/lang/Object;)Z"}, {"hashCode", "()I"}},
		"javax/print/DocPrintJob":                         {{"getPrintService", "()Ljavax/print/PrintService;"}, {"getAttributes", "()Ljavax/print/attribute/PrintJobAttributeSet;"}, {"addPrintJobListener", "(Ljavax/print/event/PrintJobListener;)V"}, {"removePrintJobListener", "(Ljavax/print/event/PrintJobListener;)V"}, {"addPrintJobAttributeListener", "(Ljavax/print/event/PrintJobAttributeListener;Ljavax/print/attribute/PrintJobAttributeSet;)V"}, {"removePrintJobAttributeListener", "(Ljavax/print/event/PrintJobAttributeListener;)V"}, {"print", "(Ljavax/print/Doc;Ljavax/print/attribute/PrintRequestAttributeSet;)V"}},
		"javax/print/MultiDocPrintService":                {{"createMultiDocPrintJob", "()Ljavax/print/MultiDocPrintJob;"}},
		"javax/print/attribute/Attribute":                 {{"getName", "()Ljava/lang/String;"}, {"getCategory", "()Ljava/lang/Class;"}},
		"javax/print/attribute/AttributeSet":              {{"get", "(Ljava/lang/Class;)Ljavax/print/attribute/Attribute;"}, {"add", "(Ljavax/print/attribute/Attribute;)Z"}, {"remove", "(Ljava/lang/Class;)Z"}, {"remove", "(Ljavax/print/attribute/Attribute;)Z"}, {"containsKey", "(Ljava/lang/Class;)Z"}, {"containsValue", "(Ljavax/print/attribute/Attribute;)Z"}, {"addAll", "(Ljavax/print/attribute/AttributeSet;)Z"}, {"size", "()I"}, {"toArray", "()[Ljavax/print/attribute/Attribute;"}, {"clear", "()V"}, {"isEmpty", "()Z"}, {"equals", "(Ljava/lang/Object;)Z"}, {"hashCode", "()I"}},
		"javax/print/attribute/DocAttributeSet":           {{"get", "(Ljava/lang/Class;)Ljavax/print/attribute/Attribute;"}, {"add", "(Ljavax/print/attribute/Attribute;)Z"}, {"remove", "(Ljava/lang/Class;)Z"}, {"remove", "(Ljavax/print/attribute/Attribute;)Z"}, {"containsKey", "(Ljava/lang/Class;)Z"}, {"containsValue", "(Ljavax/print/attribute/Attribute;)Z"}, {"addAll", "(Ljavax/print/attribute/AttributeSet;)Z"}, {"size", "()I"}, {"toArray", "()[Ljavax/print/attribute/Attribute;"}, {"clear", "()V"}, {"isEmpty", "()Z"}, {"equals", "(Ljava/lang/Object;)Z"}, {"hashCode", "()I"}},
		"javax/print/attribute/PrintJobAttributeSet":      {{"get", "(Ljava/lang/Class;)Ljavax/print/attribute/Attribute;"}, {"add", "(Ljavax/print/attribute/Attribute;)Z"}, {"remove", "(Ljava/lang/Class;)Z"}, {"remove", "(Ljavax/print/attribute/Attribute;)Z"}, {"containsKey", "(Ljava/lang/Class;)Z"}, {"containsValue", "(Ljavax/print/attribute/Attribute;)Z"}, {"addAll", "(Ljavax/print/attribute/AttributeSet;)Z"}, {"size", "()I"}, {"toArray", "()[Ljavax/print/attribute/Attribute;"}, {"clear", "()V"}, {"isEmpty", "()Z"}, {"equals", "(Ljava/lang/Object;)Z"}, {"hashCode", "()I"}},
		"javax/print/attribute/PrintRequestAttributeSet":  {{"get", "(Ljava/lang/Class;)Ljavax/print/attribute/Attribute;"}, {"add", "(Ljavax/print/attribute/Attribute;)Z"}, {"remove", "(Ljava/lang/Class;)Z"}, {"remove", "(Ljavax/print/attribute/Attribute;)Z"}, {"containsKey", "(Ljava/lang/Class;)Z"}, {"containsValue", "(Ljavax/print/attribute/Attribute;)Z"}, {"addAll", "(Ljavax/print/attribute/AttributeSet;)Z"}, {"size", "()I"}, {"toArray", "()[Ljavax/print/attribute/Attribute;"}, {"clear", "()V"}, {"isEmpty", "()Z"}, {"equals", "(Ljava/lang/Object;)Z"}, {"hashCode", "()I"}},
		"javax/print/attribute/PrintServiceAttributeSet":  {{"get", "(Ljava/lang/Class;)Ljavax/print/attribute/Attribute;"}, {"add", "(Ljavax/print/attribute/Attribute;)Z"}, {"remove", "(Ljava/lang/Class;)Z"}, {"remove", "(Ljavax/print/attribute/Attribute;)Z"}, {"containsKey", "(Ljava/lang/Class;)Z"}, {"containsValue", "(Ljavax/print/attribute/Attribute;)Z"}, {"addAll", "(Ljavax/print/attribute/AttributeSet;)Z"}, {"size", "()I"}, {"toArray", "()[Ljavax/print/attribute/Attribute;"}, {"clear", "()V"}, {"isEmpty", "()Z"}, {"equals", "(Ljava/lang/Object;)Z"}, {"hashCode", "()I"}},
		"javax/print/event/PrintJobListener":              {{"printDataTransferCompleted", "(Ljavax/print/event/PrintJobEvent;)V"}, {"printJobCompleted", "(Ljavax/print/event/PrintJobEvent;)V"}, {"printJobFailed", "(Ljavax/print/event/PrintJobEvent;)V"}, {"printJobCanceled", "(Ljavax/print/event/PrintJobEvent;)V"}, {"printJobNoMoreEvents", "(Ljavax/print/event/PrintJobEvent;)V"}, {"printJobRequiresAttention", "(Ljavax/print/event/PrintJobEvent;)V"}},
		"javax/print/event/PrintJobAttributeListener":     {{"attributeUpdate", "(Ljavax/print/event/PrintJobAttributeEvent;)V"}},
		"javax/print/event/PrintServiceAttributeListener": {{"attributeUpdate", "(Ljavax/print/event/PrintServiceAttributeEvent;)V"}},
		"javax/sound/sampled/Line":                        {{"getLineInfo", "()Ljavax/sound/sampled/Line$Info;"}, {"open", "()V"}, {"close", "()V"}, {"isOpen", "()Z"}, {"getControls", "()[Ljavax/sound/sampled/Control;"}, {"isControlSupported", "(Ljavax/sound/sampled/Control$Type;)Z"}, {"getControl", "(Ljavax/sound/sampled/Control$Type;)Ljavax/sound/sampled/Control;"}, {"addLineListener", "(Ljavax/sound/sampled/LineListener;)V"}, {"removeLineListener", "(Ljavax/sound/sampled/LineListener;)V"}},
		"javax/sound/sampled/DataLine":                    {{"getLineInfo", "()Ljavax/sound/sampled/Line$Info;"}, {"open", "()V"}, {"close", "()V"}, {"isOpen", "()Z"}, {"getControls", "()[Ljavax/sound/sampled/Control;"}, {"isControlSupported", "(Ljavax/sound/sampled/Control$Type;)Z"}, {"getControl", "(Ljavax/sound/sampled/Control$Type;)Ljavax/sound/sampled/Control;"}, {"addLineListener", "(Ljavax/sound/sampled/LineListener;)V"}, {"removeLineListener", "(Ljavax/sound/sampled/LineListener;)V"}, {"drain", "()V"}, {"flush", "()V"}, {"start", "()V"}, {"stop", "()V"}, {"isRunning", "()Z"}, {"isActive", "()Z"}, {"getFormat", "()Ljavax/sound/sampled/AudioFormat;"}, {"getBufferSize", "()I"}, {"available", "()I"}, {"getFramePosition", "()I"}, {"getLongFramePosition", "()J"}, {"getMicrosecondPosition", "()J"}, {"getLevel", "()F"}},
		"javax/sound/sampled/SourceDataLine":              {{"getLineInfo", "()Ljavax/sound/sampled/Line$Info;"}, {"open", "()V"}, {"close", "()V"}, {"isOpen", "()Z"}, {"getControls", "()[Ljavax/sound/sampled/Control;"}, {"isControlSupported", "(Ljavax/sound/sampled/Control$Type;)Z"}, {"getControl", "(Ljavax/sound/sampled/Control$Type;)Ljavax/sound/sampled/Control;"}, {"addLineListener", "(Ljavax/sound/sampled/LineListener;)V"}, {"removeLineListener", "(Ljavax/sound/sampled/LineListener;)V"}, {"drain", "()V"}, {"flush", "()V"}, {"start", "()V"}, {"stop", "()V"}, {"isRunning", "()Z"}, {"isActive", "()Z"}, {"getFormat", "()Ljavax/sound/sampled/AudioFormat;"}, {"getBufferSize", "()I"}, {"available", "()I"}, {"getFramePosition", "()I"}, {"getLongFramePosition", "()J"}, {"getMicrosecondPosition", "()J"}, {"getLevel", "()F"}, {"open", "(Ljavax/sound/sampled/AudioFormat;I)V"}, {"open", "(Ljavax/sound/sampled/AudioFormat;)V"}, {"write", "([BII)I"}},
		"javax/sound/sampled/TargetDataLine":              {{"getLineInfo", "()Ljavax/sound/sampled/Line$Info;"}, {"open", "()V"}, {"close", "()V"}, {"isOpen", "()Z"}, {"getControls", "()[Ljavax/sound/sampled/Control;"}, {"isControlSupported", "(Ljavax/sound/sampled/Control$Type;)Z"}, {"getControl", "(Ljavax/sound/sampled/Control$Type;)Ljavax/sound/sampled/Control;"}, {"addLineListener", "(Ljavax/sound/sampled/LineListener;)V"}, {"removeLineListener", "(Ljavax/sound/sampled/LineListener;)V"}, {"drain", "()V"}, {"flush", "()V"}, {"start", "()V"}, {"stop", "()V"}, {"isRunning", "()Z"}, {"isActive", "()Z"}, {"getFormat", "()Ljavax/sound/sampled/AudioFormat;"}, {"getBufferSize", "()I"}, {"available", "()I"}, {"getFramePosition", "()I"}, {"getLongFramePosition", "()J"}, {"getMicrosecondPosition", "()J"}, {"getLevel", "()F"}, {"open", "(Ljavax/sound/sampled/AudioFormat;I)V"}, {"open", "(Ljavax/sound/sampled/AudioFormat;)V"}, {"read", "([BII)I"}},
		"javax/sound/sampled/Clip":                        {{"getLineInfo", "()Ljavax/sound/sampled/Line$Info;"}, {"open", "()V"}, {"close", "()V"}, {"isOpen", "()Z"}, {"getControls", "()[Ljavax/sound/sampled/Control;"}, {"isControlSupported", "(Ljavax/sound/sampled/Control$Type;)Z"}, {"getControl", "(Ljavax/sound/sampled/Control$Type;)Ljavax/sound/sampled/Control;"}, {"addLineListener", "(Ljavax/sound/sampled/LineListener;)V"}, {"removeLineListener", "(Ljavax/sound/sampled/LineListener;)V"}, {"drain", "()V"}, {"flush", "()V"}, {"start", "()V"}, {"stop", "()V"}, {"isRunning", "()Z"}, {"isActive", "()Z"}, {"getFormat", "()Ljavax/sound/sampled/AudioFormat;"}, {"getBufferSize", "()I"}, {"available", "()I"}, {"getFramePosition", "()I"}, {"getLongFramePosition", "()J"}, {"getMicrosecondPosition", "()J"}, {"getLevel", "()F"}, {"open", "(Ljavax/sound/sampled/AudioFormat;[BII)V"}, {"open", "(Ljavax/sound/sampled/AudioInputStream;)V"}, {"getFrameLength", "()I"}, {"getMicrosecondLength", "()J"}, {"setFramePosition", "(I)V"}, {"setMicrosecondPosition", "(J)V"}, {"setLoopPoints", "(II)V"}, {"loop", "(I)V"}},
		"javax/sound/sampled/Mixer":                       {{"getMixerInfo", "()Ljavax/sound/sampled/Mixer$Info;"}, {"getSourceLineInfo", "()[Ljavax/sound/sampled/Line$Info;"}, {"getTargetLineInfo", "()[Ljavax/sound/sampled/Line$Info;"}, {"getSourceLineInfo", "(Ljavax/sound/sampled/Line$Info;)[Ljavax/sound/sampled/Line$Info;"}, {"getTargetLineInfo", "(Ljavax/sound/sampled/Line$Info;)[Ljavax/sound/sampled/Line$Info;"}, {"isLineSupported", "(Ljavax/sound/sampled/Line$Info;)Z"}, {"getLine", "(Ljavax/sound/sampled/Line$Info;)Ljavax/sound/sampled/Line;"}, {"getMaxLines", "(Ljavax/sound/sampled/Line$Info;)I"}, {"getSourceLines", "()[Ljavax/sound/sampled/Line;"}, {"getTargetLines", "()[Ljavax/sound/sampled/Line;"}, {"synchronize", "([Ljavax/sound/sampled/Line;Z)V"}, {"unsynchronize", "([Ljavax/sound/sampled/Line;)V"}, {"isSynchronizationSupported", "([Ljavax/sound/sampled/Line;Z)Z"}, {"getLineInfo", "()Ljavax/sound/sampled/Line$Info;"}, {"open", "()V"}, {"close", "()V"}, {"isOpen", "()Z"}, {"getControls", "()[Ljavax/sound/sampled/Control;"}, {"isControlSupported", "(Ljavax/sound/sampled/Control$Type;)Z"}, {"getControl", "(Ljavax/sound/sampled/Control$Type;)Ljavax/sound/sampled/Control;"}, {"addLineListener", "(Ljavax/sound/sampled/LineListener;)V"}, {"removeLineListener", "(Ljavax/sound/sampled/LineListener;)V"}},
		"javax/sound/sampled/LineListener":                {{"update", "(Ljavax/sound/sampled/LineEvent;)V"}},
		"javax/sound/midi/MidiDevice":                     {{"getDeviceInfo", "()Ljavax/sound/midi/MidiDevice$Info;"}, {"open", "()V"}, {"close", "()V"}, {"isOpen", "()Z"}, {"getMicrosecondPosition", "()J"}, {"getMaxReceivers", "()I"}, {"getMaxTransmitters", "()I"}, {"getReceiver", "()Ljavax/sound/midi/Receiver;"}, {"getReceivers", "()Ljava/util/List;"}, {"getTransmitter", "()Ljavax/sound/midi/Transmitter;"}, {"getTransmitters", "()Ljava/util/List;"}},
		"javax/sound/midi/Sequencer":                      {{"getDeviceInfo", "()Ljavax/sound/midi/MidiDevice$Info;"}, {"open", "()V"}, {"close", "()V"}, {"isOpen", "()Z"}, {"getMicrosecondPosition", "()J"}, {"getMaxReceivers", "()I"}, {"getMaxTransmitters", "()I"}, {"getReceiver", "()Ljavax/sound/midi/Receiver;"}, {"getReceivers", "()Ljava/util/List;"}, {"getTransmitter", "()Ljavax/sound/midi/Transmitter;"}, {"getTransmitters", "()Ljava/util/List;"}, {"setSequence", "(Ljavax/sound/midi/Sequence;)V"}, {"setSequence", "(Ljava/io/InputStream;)V"}, {"getSequence", "()Ljavax/sound/midi/Sequence;"}, {"start", "()V"}, {"stop", "()V"}, {"isRunning", "()Z"}, {"startRecording", "()V"}, {"stopRecording", "()V"}, {"isRecording", "()Z"}, {"recordEnable", "(Ljavax/sound/midi/Track;I)V"}, {"recordDisable", "(Ljavax/sound/midi/Track;)V"}, {"getTempoInBPM", "()F"}, {"setTempoInBPM", "(F)V"}, {"getTempoInMPQ", "()F"}, {"setTempoInMPQ", "(F)V"}, {"setTempoFactor", "(F)V"}, {"getTempoFactor", "()F"}, {"getTickLength", "()J"}, {"getTickPosition", "()J"}, {"setTickPosition", "(J)V"}, {"getMicrosecondLength", "()J"}, {"setMicrosecondPosition", "(J)V"}, {"setMasterSyncMode", "(Ljavax/sound/midi/Sequencer$SyncMode;)V"}, {"getMasterSyncMode", "()Ljavax/sound/midi/Sequencer$SyncMode;"}, {"getMasterSyncModes", "()[Ljavax/sound/midi/Sequencer$SyncMode;"}, {"setSlaveSyncMode", "(Ljavax/sound/midi/Sequencer$SyncMode;)V"}, {"getSlaveSyncMode", "()Ljavax/sound/midi/Sequencer$SyncMode;"}, {"getSlaveSyncModes", "()[Ljavax/sound/midi/Sequencer$SyncMode;"}, {"setTrackMute", "(IZ)V"}, {"getTrackMute", "(I)Z"}, {"setTrackSolo", "(IZ)V"}, {"getTrackSolo", "(I)Z"}, {"addMetaEventListener", "(Ljavax/sound/midi/MetaEventListener;)Z"}, {"removeMetaEventListener", "(Ljavax/sound/midi/MetaEventListener;)V"}, {"addControllerEventListener", "(Ljavax/sound/midi/ControllerEventListener;[I)[I"}, {"removeControllerEventListener", "(Ljavax/sound/midi/ControllerEventListener;[I)[I"}, {"setLoopStartPoint", "(J)V"}, {"getLoopStartPoint", "()J"}, {"setLoopEndPoint", "(J)V"}, {"getLoopEndPoint", "()J"}, {"setLoopCount", "(I)V"}, {"getLoopCount", "()I"}},
		"javax/sound/midi/Synthesizer":                    {{"getDeviceInfo", "()Ljavax/sound/midi/MidiDevice$Info;"}, {"open", "()V"}, {"close", "()V"}, {"isOpen", "()Z"}, {"getMicrosecondPosition", "()J"}, {"getMaxReceivers", "()I"}, {"getMaxTransmitters", "()I"}, {"getReceiver", "()Ljavax/sound/midi/Receiver;"}, {"getReceivers", "()Ljava/util/List;"}, {"getTransmitter", "()Ljavax/sound/midi/Transmitter;"}, {"getTransmitters", "()Ljava/util/List;"}, {"getMaxPolyphony", "()I"}, {"getLatency", "()J"}, {"getChannels", "()[Ljavax/sound/midi/MidiChannel;"}, {"getVoiceStatus", "()[Ljavax/sound/midi/VoiceStatus;"}, {"isSoundbankSupported", "(Ljavax/sound/midi/Soundbank;)Z"}, {"loadInstrument", "(Ljavax/sound/midi/Instrument;)Z"}, {"unloadInstrument", "(Ljavax/sound/midi/Instrument;)V"}, {"remapInstrument", "(Ljavax/sound/midi/Instrument;Ljavax/sound/midi/Instrument;)Z"}, {"getDefaultSoundbank", "()Ljavax/sound/midi/Soundbank;"}, {"getAvailableInstruments", "()[Ljavax/sound/midi/Instrument;"}, {"getLoadedInstruments", "()[Ljavax/sound/midi/Instrument;"}, {"loadAllInstruments", "(Ljavax/sound/midi/Soundbank;)Z"}, {"unloadAllInstruments", "(Ljavax/sound/midi/Soundbank;)V"}, {"loadInstruments", "(Ljavax/sound/midi/Soundbank;[Ljavax/sound/midi/Patch;)Z"}, {"unloadInstruments", "(Ljavax/sound/midi/Soundbank;[Ljavax/sound/midi/Patch;)V"}},
		"javax/sound/midi/Receiver":                       {{"send", "(Ljavax/sound/midi/MidiMessage;J)V"}, {"close", "()V"}},
		"javax/sound/midi/MidiDeviceReceiver":             {{"send", "(Ljavax/sound/midi/MidiMessage;J)V"}, {"close", "()V"}, {"getMidiDevice", "()Ljavax/sound/midi/MidiDevice;"}},
		"javax/sound/midi/Transmitter":                    {{"setReceiver", "(Ljavax/sound/midi/Receiver;)V"}, {"getReceiver", "()Ljavax/sound/midi/Receiver;"}, {"close", "()V"}},
		"javax/sound/midi/MidiDeviceTransmitter":          {{"setReceiver", "(Ljavax/sound/midi/Receiver;)V"}, {"getReceiver", "()Ljavax/sound/midi/Receiver;"}, {"close", "()V"}, {"getMidiDevice", "()Ljavax/sound/midi/MidiDevice;"}},
		"javax/sound/midi/MidiChannel":                    {{"noteOn", "(II)V"}, {"noteOff", "(II)V"}, {"noteOff", "(I)V"}, {"setPolyPressure", "(II)V"}, {"getPolyPressure", "(I)I"}, {"setChannelPressure", "(I)V"}, {"getChannelPressure", "()I"}, {"controlChange", "(II)V"}, {"getController", "(I)I"}, {"programChange", "(I)V"}, {"programChange", "(II)V"}, {"getProgram", "()I"}, {"setPitchBend", "(I)V"}, {"getPitchBend", "()I"}, {"resetAllControllers", "()V"}, {"allNotesOff", "()V"}, {"allSoundOff", "()V"}, {"localControl", "(Z)Z"}, {"setMono", "(Z)V"}, {"getMono", "()Z"}, {"setOmni", "(Z)V"}, {"getOmni", "()Z"}, {"setMute", "(Z)V"}, {"getMute", "()Z"}, {"setSolo", "(Z)V"}, {"getSolo", "()Z"}},
		"javax/sound/midi/Soundbank":                      {{"getName", "()Ljava/lang/String;"}, {"getVersion", "()Ljava/lang/String;"}, {"getVendor", "()Ljava/lang/String;"}, {"getDescription", "()Ljava/lang/String;"}, {"getResources", "()[Ljavax/sound/midi/SoundbankResource;"}, {"getInstruments", "()[Ljavax/sound/midi/Instrument;"}, {"getInstrument", "(Ljavax/sound/midi/Patch;)Ljavax/sound/midi/Instrument;"}},
		"javax/sound/midi/MetaEventListener":              {{"meta", "(Ljavax/sound/midi/MetaMessage;)V"}},
		"javax/sound/midi/ControllerEventListener":        {{"controlChange", "(Ljavax/sound/midi/ShortMessage;)V"}},
	} {
		d := builtinDefs[name]
		d.Methods = ms
		builtinDefs[name] = d
	}
	for k, v := range map[string]int{
		"javax/print/ServiceUIFactory.DIALOG_UI":                 2,
		"javax/print/ServiceUIFactory.JCOMPONENT_UI":             0,
		"javax/print/ServiceUIFactory.OTHER_UI":                  4,
		"javax/print/ServiceUIFactory.PANEL_UI":                  1,
		"javax/print/ServiceUIFactory.STANDARD_DIALOG":           0,
		"javax/print/ServiceUIFactory.WIZARD_UI":                 3,
		"javax/print/attribute/Size2DSyntax.INCH":                25400,
		"javax/print/attribute/Size2DSyntax.MM":                  1000,
		"javax/print/attribute/standard/MediaSize.INCH":          25400,
		"javax/print/attribute/standard/MediaSize.MM":            1000,
		"javax/print/event/PrintJobEvent.DATA_TRANSFER_COMPLETE": 106,
		"javax/print/event/PrintJobEvent.JOB_CANCELED":           101,
		"javax/print/event/PrintJobEvent.JOB_COMPLETE":           102,
		"javax/print/event/PrintJobEvent.JOB_FAILED":             103,
		"javax/print/event/PrintJobEvent.NO_MORE_EVENTS":         105,
		"javax/print/event/PrintJobEvent.REQUIRES_ATTENTION":     104,
		"javax/sound/midi/MetaMessage.META":                      255,
		"javax/sound/midi/MidiFileFormat.UNKNOWN_LENGTH":         -1,
		"javax/sound/midi/Sequence.PPQ":                          0,
		"javax/sound/midi/Sequence.SMPTE_24":                     1103101952,
		"javax/sound/midi/Sequence.SMPTE_25":                     1103626240,
		"javax/sound/midi/Sequence.SMPTE_30":                     1106247680,
		"javax/sound/midi/Sequence.SMPTE_30DROP":                 1106231951,
		"javax/sound/midi/Sequencer.LOOP_CONTINUOUSLY":           -1,
		"javax/sound/midi/ShortMessage.ACTIVE_SENSING":           254,
		"javax/sound/midi/ShortMessage.CHANNEL_PRESSURE":         208,
		"javax/sound/midi/ShortMessage.CONTINUE":                 251,
		"javax/sound/midi/ShortMessage.CONTROL_CHANGE":           176,
		"javax/sound/midi/ShortMessage.END_OF_EXCLUSIVE":         247,
		"javax/sound/midi/ShortMessage.MIDI_TIME_CODE":           241,
		"javax/sound/midi/ShortMessage.NOTE_OFF":                 128,
		"javax/sound/midi/ShortMessage.NOTE_ON":                  144,
		"javax/sound/midi/ShortMessage.PITCH_BEND":               224,
		"javax/sound/midi/ShortMessage.POLY_PRESSURE":            160,
		"javax/sound/midi/ShortMessage.PROGRAM_CHANGE":           192,
		"javax/sound/midi/ShortMessage.SONG_POSITION_POINTER":    242,
		"javax/sound/midi/ShortMessage.SONG_SELECT":              243,
		"javax/sound/midi/ShortMessage.START":                    250,
		"javax/sound/midi/ShortMessage.STOP":                     252,
		"javax/sound/midi/ShortMessage.SYSTEM_RESET":             255,
		"javax/sound/midi/ShortMessage.TIMING_CLOCK":             248,
		"javax/sound/midi/ShortMessage.TUNE_REQUEST":             246,
		"javax/sound/midi/SysexMessage.SPECIAL_SYSTEM_EXCLUSIVE": 247,
		"javax/sound/midi/SysexMessage.SYSTEM_EXCLUSIVE":         240,
		"javax/sound/sampled/AudioSystem.NOT_SPECIFIED":          -1,
		"javax/sound/sampled/Clip.LOOP_CONTINUOUSLY":             -1,
	} {
		staticKinds[k] = fmt.Sprintf("lit_%d", v)
	}
	for k, v := range map[string]int{
		"javax/print/DocFlavor.hostEncoding": 0,
	} {
		staticKinds[k] = fmt.Sprintf("psstr_%d", v)
	}
	for k, v := range map[string]int{
		"javax/print/DocFlavor$STRING.TEXT_PLAIN":                                  0,
		"javax/print/DocFlavor$STRING.TEXT_HTML":                                   1,
		"javax/print/DocFlavor$BYTE_ARRAY.TEXT_PLAIN_HOST":                         2,
		"javax/print/DocFlavor$BYTE_ARRAY.TEXT_PLAIN_UTF_8":                        3,
		"javax/print/DocFlavor$BYTE_ARRAY.TEXT_PLAIN_UTF_16":                       4,
		"javax/print/DocFlavor$BYTE_ARRAY.TEXT_PLAIN_UTF_16BE":                     5,
		"javax/print/DocFlavor$BYTE_ARRAY.TEXT_PLAIN_UTF_16LE":                     6,
		"javax/print/DocFlavor$BYTE_ARRAY.TEXT_PLAIN_US_ASCII":                     7,
		"javax/print/DocFlavor$BYTE_ARRAY.TEXT_HTML_HOST":                          8,
		"javax/print/DocFlavor$BYTE_ARRAY.TEXT_HTML_UTF_8":                         9,
		"javax/print/DocFlavor$BYTE_ARRAY.TEXT_HTML_UTF_16":                        10,
		"javax/print/DocFlavor$BYTE_ARRAY.TEXT_HTML_UTF_16BE":                      11,
		"javax/print/DocFlavor$BYTE_ARRAY.TEXT_HTML_UTF_16LE":                      12,
		"javax/print/DocFlavor$BYTE_ARRAY.TEXT_HTML_US_ASCII":                      13,
		"javax/print/DocFlavor$BYTE_ARRAY.PDF":                                     14,
		"javax/print/DocFlavor$BYTE_ARRAY.POSTSCRIPT":                              15,
		"javax/print/DocFlavor$BYTE_ARRAY.PCL":                                     16,
		"javax/print/DocFlavor$BYTE_ARRAY.GIF":                                     17,
		"javax/print/DocFlavor$BYTE_ARRAY.JPEG":                                    18,
		"javax/print/DocFlavor$BYTE_ARRAY.PNG":                                     19,
		"javax/print/DocFlavor$BYTE_ARRAY.AUTOSENSE":                               20,
		"javax/print/DocFlavor$INPUT_STREAM.TEXT_PLAIN_HOST":                       21,
		"javax/print/DocFlavor$INPUT_STREAM.TEXT_PLAIN_UTF_8":                      22,
		"javax/print/DocFlavor$INPUT_STREAM.TEXT_PLAIN_UTF_16":                     23,
		"javax/print/DocFlavor$INPUT_STREAM.TEXT_PLAIN_UTF_16BE":                   24,
		"javax/print/DocFlavor$INPUT_STREAM.TEXT_PLAIN_UTF_16LE":                   25,
		"javax/print/DocFlavor$INPUT_STREAM.TEXT_PLAIN_US_ASCII":                   26,
		"javax/print/DocFlavor$INPUT_STREAM.TEXT_HTML_HOST":                        27,
		"javax/print/DocFlavor$INPUT_STREAM.TEXT_HTML_UTF_8":                       28,
		"javax/print/DocFlavor$INPUT_STREAM.TEXT_HTML_UTF_16":                      29,
		"javax/print/DocFlavor$INPUT_STREAM.TEXT_HTML_UTF_16BE":                    30,
		"javax/print/DocFlavor$INPUT_STREAM.TEXT_HTML_UTF_16LE":                    31,
		"javax/print/DocFlavor$INPUT_STREAM.TEXT_HTML_US_ASCII":                    32,
		"javax/print/DocFlavor$INPUT_STREAM.PDF":                                   33,
		"javax/print/DocFlavor$INPUT_STREAM.POSTSCRIPT":                            34,
		"javax/print/DocFlavor$INPUT_STREAM.PCL":                                   35,
		"javax/print/DocFlavor$INPUT_STREAM.GIF":                                   36,
		"javax/print/DocFlavor$INPUT_STREAM.JPEG":                                  37,
		"javax/print/DocFlavor$INPUT_STREAM.PNG":                                   38,
		"javax/print/DocFlavor$INPUT_STREAM.AUTOSENSE":                             39,
		"javax/print/DocFlavor$URL.TEXT_PLAIN_HOST":                                40,
		"javax/print/DocFlavor$URL.TEXT_PLAIN_UTF_8":                               41,
		"javax/print/DocFlavor$URL.TEXT_HTML_HOST":                                 42,
		"javax/print/DocFlavor$URL.TEXT_HTML_UTF_8":                                43,
		"javax/print/DocFlavor$URL.PDF":                                            44,
		"javax/print/DocFlavor$URL.POSTSCRIPT":                                     45,
		"javax/print/DocFlavor$URL.GIF":                                            46,
		"javax/print/DocFlavor$URL.JPEG":                                           47,
		"javax/print/DocFlavor$URL.PNG":                                            48,
		"javax/print/DocFlavor$URL.AUTOSENSE":                                      49,
		"javax/print/DocFlavor$CHAR_ARRAY.TEXT_PLAIN":                              50,
		"javax/print/DocFlavor$CHAR_ARRAY.TEXT_HTML":                               51,
		"javax/print/DocFlavor$READER.TEXT_PLAIN":                                  52,
		"javax/print/DocFlavor$READER.TEXT_HTML":                                   53,
		"javax/print/DocFlavor$SERVICE_FORMATTED.PAGEABLE":                         54,
		"javax/print/DocFlavor$SERVICE_FORMATTED.PRINTABLE":                        55,
		"javax/print/attribute/standard/OrientationRequested.PORTRAIT":             56,
		"javax/print/attribute/standard/OrientationRequested.LANDSCAPE":            57,
		"javax/print/attribute/standard/OrientationRequested.REVERSE_LANDSCAPE":    58,
		"javax/print/attribute/standard/OrientationRequested.REVERSE_PORTRAIT":     59,
		"javax/print/attribute/standard/Chromaticity.MONOCHROME":                   60,
		"javax/print/attribute/standard/Chromaticity.COLOR":                        61,
		"javax/print/attribute/standard/PrintQuality.DRAFT":                        62,
		"javax/print/attribute/standard/PrintQuality.NORMAL":                       63,
		"javax/print/attribute/standard/PrintQuality.HIGH":                         64,
		"javax/print/attribute/standard/Sides.ONE_SIDED":                           65,
		"javax/print/attribute/standard/Sides.TWO_SIDED_LONG_EDGE":                 66,
		"javax/print/attribute/standard/Sides.TWO_SIDED_SHORT_EDGE":                67,
		"javax/print/attribute/standard/Sides.DUPLEX":                              68,
		"javax/print/attribute/standard/Sides.TUMBLE":                              69,
		"javax/print/attribute/standard/Finishings.NONE":                           70,
		"javax/print/attribute/standard/Finishings.STAPLE":                         71,
		"javax/print/attribute/standard/Finishings.COVER":                          72,
		"javax/print/attribute/standard/Finishings.BIND":                           73,
		"javax/print/attribute/standard/Finishings.SADDLE_STITCH":                  74,
		"javax/print/attribute/standard/Finishings.EDGE_STITCH":                    75,
		"javax/print/attribute/standard/Finishings.STAPLE_TOP_LEFT":                76,
		"javax/print/attribute/standard/Finishings.STAPLE_BOTTOM_LEFT":             77,
		"javax/print/attribute/standard/Finishings.STAPLE_TOP_RIGHT":               78,
		"javax/print/attribute/standard/Finishings.STAPLE_BOTTOM_RIGHT":            79,
		"javax/print/attribute/standard/Finishings.EDGE_STITCH_LEFT":               80,
		"javax/print/attribute/standard/Finishings.EDGE_STITCH_TOP":                81,
		"javax/print/attribute/standard/Finishings.EDGE_STITCH_RIGHT":              82,
		"javax/print/attribute/standard/Finishings.EDGE_STITCH_BOTTOM":             83,
		"javax/print/attribute/standard/Finishings.STAPLE_DUAL_LEFT":               84,
		"javax/print/attribute/standard/Finishings.STAPLE_DUAL_TOP":                85,
		"javax/print/attribute/standard/Finishings.STAPLE_DUAL_RIGHT":              86,
		"javax/print/attribute/standard/Finishings.STAPLE_DUAL_BOTTOM":             87,
		"javax/print/attribute/standard/SheetCollate.UNCOLLATED":                   88,
		"javax/print/attribute/standard/SheetCollate.COLLATED":                     89,
		"javax/print/attribute/standard/PrinterState.UNKNOWN":                      90,
		"javax/print/attribute/standard/PrinterState.IDLE":                         91,
		"javax/print/attribute/standard/PrinterState.PROCESSING":                   92,
		"javax/print/attribute/standard/PrinterState.STOPPED":                      93,
		"javax/print/attribute/standard/PrinterIsAcceptingJobs.NOT_ACCEPTING_JOBS": 94,
		"javax/print/attribute/standard/PrinterIsAcceptingJobs.ACCEPTING_JOBS":     95,
		"javax/print/attribute/standard/ColorSupported.NOT_SUPPORTED":              96,
		"javax/print/attribute/standard/ColorSupported.SUPPORTED":                  97,
		"javax/print/attribute/standard/JobState.UNKNOWN":                          98,
		"javax/print/attribute/standard/JobState.PENDING":                          99,
		"javax/print/attribute/standard/JobState.PENDING_HELD":                     100,
		"javax/print/attribute/standard/JobState.PROCESSING":                       101,
		"javax/print/attribute/standard/JobState.PROCESSING_STOPPED":               102,
		"javax/print/attribute/standard/JobState.CANCELED":                         103,
		"javax/print/attribute/standard/JobState.ABORTED":                          104,
		"javax/print/attribute/standard/JobState.COMPLETED":                        105,
		"javax/print/attribute/standard/MediaSizeName.ISO_A0":                      106,
		"javax/print/attribute/standard/MediaSizeName.ISO_A1":                      107,
		"javax/print/attribute/standard/MediaSizeName.ISO_A2":                      108,
		"javax/print/attribute/standard/MediaSizeName.ISO_A3":                      109,
		"javax/print/attribute/standard/MediaSizeName.ISO_A4":                      110,
		"javax/print/attribute/standard/MediaSizeName.ISO_A5":                      111,
		"javax/print/attribute/standard/MediaSizeName.ISO_A6":                      112,
		"javax/print/attribute/standard/MediaSizeName.ISO_A7":                      113,
		"javax/print/attribute/standard/MediaSizeName.ISO_A8":                      114,
		"javax/print/attribute/standard/MediaSizeName.ISO_A9":                      115,
		"javax/print/attribute/standard/MediaSizeName.ISO_A10":                     116,
		"javax/print/attribute/standard/MediaSizeName.ISO_B0":                      117,
		"javax/print/attribute/standard/MediaSizeName.ISO_B1":                      118,
		"javax/print/attribute/standard/MediaSizeName.ISO_B2":                      119,
		"javax/print/attribute/standard/MediaSizeName.ISO_B3":                      120,
		"javax/print/attribute/standard/MediaSizeName.ISO_B4":                      121,
		"javax/print/attribute/standard/MediaSizeName.ISO_B5":                      122,
		"javax/print/attribute/standard/MediaSizeName.ISO_B6":                      123,
		"javax/print/attribute/standard/MediaSizeName.ISO_B7":                      124,
		"javax/print/attribute/standard/MediaSizeName.ISO_B8":                      125,
		"javax/print/attribute/standard/MediaSizeName.ISO_B9":                      126,
		"javax/print/attribute/standard/MediaSizeName.ISO_B10":                     127,
		"javax/print/attribute/standard/MediaSizeName.JIS_B0":                      128,
		"javax/print/attribute/standard/MediaSizeName.JIS_B1":                      129,
		"javax/print/attribute/standard/MediaSizeName.JIS_B2":                      130,
		"javax/print/attribute/standard/MediaSizeName.JIS_B3":                      131,
		"javax/print/attribute/standard/MediaSizeName.JIS_B4":                      132,
		"javax/print/attribute/standard/MediaSizeName.JIS_B5":                      133,
		"javax/print/attribute/standard/MediaSizeName.JIS_B6":                      134,
		"javax/print/attribute/standard/MediaSizeName.JIS_B7":                      135,
		"javax/print/attribute/standard/MediaSizeName.JIS_B8":                      136,
		"javax/print/attribute/standard/MediaSizeName.JIS_B9":                      137,
		"javax/print/attribute/standard/MediaSizeName.JIS_B10":                     138,
		"javax/print/attribute/standard/MediaSizeName.ISO_C0":                      139,
		"javax/print/attribute/standard/MediaSizeName.ISO_C1":                      140,
		"javax/print/attribute/standard/MediaSizeName.ISO_C2":                      141,
		"javax/print/attribute/standard/MediaSizeName.ISO_C3":                      142,
		"javax/print/attribute/standard/MediaSizeName.ISO_C4":                      143,
		"javax/print/attribute/standard/MediaSizeName.ISO_C5":                      144,
		"javax/print/attribute/standard/MediaSizeName.ISO_C6":                      145,
		"javax/print/attribute/standard/MediaSizeName.NA_LETTER":                   146,
		"javax/print/attribute/standard/MediaSizeName.NA_LEGAL":                    147,
		"javax/print/attribute/standard/MediaSizeName.EXECUTIVE":                   148,
		"javax/print/attribute/standard/MediaSizeName.LEDGER":                      149,
		"javax/print/attribute/standard/MediaSizeName.TABLOID":                     150,
		"javax/print/attribute/standard/MediaSizeName.INVOICE":                     151,
		"javax/print/attribute/standard/MediaSizeName.FOLIO":                       152,
		"javax/print/attribute/standard/MediaSizeName.QUARTO":                      153,
		"javax/print/attribute/standard/MediaSizeName.JAPANESE_POSTCARD":           154,
		"javax/print/attribute/standard/MediaSizeName.JAPANESE_DOUBLE_POSTCARD":    155,
		"javax/print/attribute/standard/MediaSizeName.A":                           156,
		"javax/print/attribute/standard/MediaSizeName.B":                           157,
		"javax/print/attribute/standard/MediaSizeName.C":                           158,
		"javax/print/attribute/standard/MediaSizeName.D":                           159,
		"javax/print/attribute/standard/MediaSizeName.E":                           160,
		"javax/print/attribute/standard/MediaSizeName.ISO_DESIGNATED_LONG":         161,
		"javax/print/attribute/standard/MediaSizeName.ITALY_ENVELOPE":              162,
		"javax/print/attribute/standard/MediaSizeName.MONARCH_ENVELOPE":            163,
		"javax/print/attribute/standard/MediaSizeName.PERSONAL_ENVELOPE":           164,
		"javax/print/attribute/standard/MediaSizeName.NA_NUMBER_9_ENVELOPE":        165,
		"javax/print/attribute/standard/MediaSizeName.NA_NUMBER_10_ENVELOPE":       166,
		"javax/print/attribute/standard/MediaSizeName.NA_NUMBER_11_ENVELOPE":       167,
		"javax/print/attribute/standard/MediaSizeName.NA_NUMBER_12_ENVELOPE":       168,
		"javax/print/attribute/standard/MediaSizeName.NA_NUMBER_14_ENVELOPE":       169,
		"javax/print/attribute/standard/MediaSizeName.NA_6X9_ENVELOPE":             170,
		"javax/print/attribute/standard/MediaSizeName.NA_7X9_ENVELOPE":             171,
		"javax/print/attribute/standard/MediaSizeName.NA_9X11_ENVELOPE":            172,
		"javax/print/attribute/standard/MediaSizeName.NA_9X12_ENVELOPE":            173,
		"javax/print/attribute/standard/MediaSizeName.NA_10X13_ENVELOPE":           174,
		"javax/print/attribute/standard/MediaSizeName.NA_10X14_ENVELOPE":           175,
		"javax/print/attribute/standard/MediaSizeName.NA_10X15_ENVELOPE":           176,
		"javax/print/attribute/standard/MediaSizeName.NA_5X7":                      177,
		"javax/print/attribute/standard/MediaSizeName.NA_8X10":                     178,
		"javax/print/attribute/standard/MediaTray.TOP":                             179,
		"javax/print/attribute/standard/MediaTray.MIDDLE":                          180,
		"javax/print/attribute/standard/MediaTray.BOTTOM":                          181,
		"javax/print/attribute/standard/MediaTray.ENVELOPE":                        182,
		"javax/print/attribute/standard/MediaTray.MANUAL":                          183,
		"javax/print/attribute/standard/MediaTray.LARGE_CAPACITY":                  184,
		"javax/print/attribute/standard/MediaTray.MAIN":                            185,
		"javax/print/attribute/standard/MediaTray.SIDE":                            186,
		"javax/print/attribute/standard/PrinterStateReason.OTHER":                  187,
		"javax/print/attribute/standard/PrinterStateReason.MEDIA_NEEDED":           188,
		"javax/print/attribute/standard/PrinterStateReason.MEDIA_JAM":              189,
		"javax/print/attribute/standard/PrinterStateReason.PAUSED":                 190,
		"javax/print/attribute/standard/PrinterStateReason.TONER_LOW":              191,
		"javax/print/attribute/standard/PrinterStateReason.TONER_EMPTY":            192,
		"javax/print/attribute/standard/PrinterStateReason.DOOR_OPEN":              193,
		"javax/print/attribute/standard/PrinterStateReason.MEDIA_EMPTY":            194,
		"javax/print/attribute/standard/PrinterStateReason.INTERLOCK_OPEN":         195,
		"javax/print/attribute/standard/PrinterStateReason.COVER_OPEN":             196,
		"javax/print/attribute/standard/JobStateReason.JOB_INCOMING":               197,
		"javax/print/attribute/standard/JobStateReason.JOB_OUTGOING":               198,
		"javax/print/attribute/standard/JobStateReason.JOB_QUEUED":                 199,
		"javax/print/attribute/standard/JobStateReason.JOB_PRINTING":               200,
		"javax/print/attribute/standard/JobStateReason.JOB_COMPLETED_SUCCESSFULLY": 201,
		"javax/print/attribute/standard/JobStateReason.JOB_CANCELED_BY_USER":       202,
		"javax/print/attribute/standard/JobStateReason.JOB_COMPLETED_WITH_ERRORS":  203,
		"javax/print/attribute/standard/MediaSize$ISO.A0":                          204,
		"javax/print/attribute/standard/MediaSize$ISO.A1":                          205,
		"javax/print/attribute/standard/MediaSize$ISO.A2":                          206,
		"javax/print/attribute/standard/MediaSize$ISO.A3":                          207,
		"javax/print/attribute/standard/MediaSize$ISO.A4":                          208,
		"javax/print/attribute/standard/MediaSize$ISO.A5":                          209,
		"javax/print/attribute/standard/MediaSize$ISO.A6":                          210,
		"javax/print/attribute/standard/MediaSize$ISO.A7":                          211,
		"javax/print/attribute/standard/MediaSize$ISO.A8":                          212,
		"javax/print/attribute/standard/MediaSize$ISO.A9":                          213,
		"javax/print/attribute/standard/MediaSize$ISO.A10":                         214,
		"javax/print/attribute/standard/MediaSize$ISO.B0":                          215,
		"javax/print/attribute/standard/MediaSize$ISO.B1":                          216,
		"javax/print/attribute/standard/MediaSize$ISO.B2":                          217,
		"javax/print/attribute/standard/MediaSize$ISO.B3":                          218,
		"javax/print/attribute/standard/MediaSize$ISO.B4":                          219,
		"javax/print/attribute/standard/MediaSize$ISO.B5":                          220,
		"javax/print/attribute/standard/MediaSize$ISO.B6":                          221,
		"javax/print/attribute/standard/MediaSize$ISO.B7":                          222,
		"javax/print/attribute/standard/MediaSize$ISO.B8":                          223,
		"javax/print/attribute/standard/MediaSize$ISO.B9":                          224,
		"javax/print/attribute/standard/MediaSize$ISO.B10":                         225,
		"javax/print/attribute/standard/MediaSize$ISO.C3":                          226,
		"javax/print/attribute/standard/MediaSize$ISO.C4":                          227,
		"javax/print/attribute/standard/MediaSize$ISO.C5":                          228,
		"javax/print/attribute/standard/MediaSize$ISO.C6":                          229,
		"javax/print/attribute/standard/MediaSize$ISO.DESIGNATED_LONG":             230,
		"javax/print/attribute/standard/MediaSize$NA.LETTER":                       231,
		"javax/print/attribute/standard/MediaSize$NA.LEGAL":                        232,
		"javax/print/attribute/standard/MediaSize$NA.NA_5X7":                       233,
		"javax/print/attribute/standard/MediaSize$NA.NA_8X10":                      234,
		"javax/print/attribute/standard/MediaSize$NA.EXECUTIVE":                    235,
		"javax/print/attribute/standard/MediaSize$NA.LEDGER":                       236,
		"javax/print/attribute/standard/MediaSize$NA.TABLOID":                      237,
		"javax/print/attribute/standard/MediaSize$NA.INVOICE":                      238,
		"javax/print/attribute/standard/MediaSize$NA.FOLIO":                        239,
		"javax/print/attribute/standard/MediaSize$NA.QUARTO":                       240,
		"javax/print/attribute/standard/MediaSize$JIS.B0":                          241,
		"javax/print/attribute/standard/MediaSize$JIS.B1":                          242,
		"javax/print/attribute/standard/MediaSize$JIS.B2":                          243,
		"javax/print/attribute/standard/MediaSize$JIS.B3":                          244,
		"javax/print/attribute/standard/MediaSize$JIS.B4":                          245,
		"javax/print/attribute/standard/MediaSize$JIS.B5":                          246,
		"javax/print/attribute/standard/MediaSize$JIS.B6":                          247,
		"javax/print/attribute/standard/MediaSize$JIS.B7":                          248,
		"javax/print/attribute/standard/MediaSize$JIS.B8":                          249,
		"javax/print/attribute/standard/MediaSize$JIS.B9":                          250,
		"javax/print/attribute/standard/MediaSize$JIS.B10":                         251,
		"javax/print/attribute/standard/MediaSize$Other.NA_LETTER":                 252,
		"javax/print/attribute/standard/MediaSize$Other.NA_LEGAL":                  253,
		"javax/print/attribute/standard/MediaSize$Other.JAPANESE_POSTCARD":         254,
		"javax/print/attribute/standard/MediaSize$Other.JAPANESE_DOUBLE_POSTCARD":  255,
		"javax/sound/sampled/AudioFormat$Encoding.PCM_SIGNED":                      256,
		"javax/sound/sampled/AudioFormat$Encoding.PCM_UNSIGNED":                    257,
		"javax/sound/sampled/AudioFormat$Encoding.PCM_FLOAT":                       258,
		"javax/sound/sampled/AudioFormat$Encoding.ULAW":                            259,
		"javax/sound/sampled/AudioFormat$Encoding.ALAW":                            260,
		"javax/sound/sampled/AudioFileFormat$Type.WAVE":                            261,
		"javax/sound/sampled/AudioFileFormat$Type.AU":                              262,
		"javax/sound/sampled/AudioFileFormat$Type.AIFF":                            263,
		"javax/sound/sampled/AudioFileFormat$Type.AIFC":                            264,
		"javax/sound/sampled/AudioFileFormat$Type.SND":                             265,
		"javax/sound/sampled/LineEvent$Type.OPEN":                                  266,
		"javax/sound/sampled/LineEvent$Type.CLOSE":                                 267,
		"javax/sound/sampled/LineEvent$Type.START":                                 268,
		"javax/sound/sampled/LineEvent$Type.STOP":                                  269,
		"javax/sound/sampled/BooleanControl$Type.MUTE":                             270,
		"javax/sound/sampled/BooleanControl$Type.APPLY_REVERB":                     271,
		"javax/sound/sampled/FloatControl$Type.MASTER_GAIN":                        272,
		"javax/sound/sampled/FloatControl$Type.AUX_SEND":                           273,
		"javax/sound/sampled/FloatControl$Type.AUX_RETURN":                         274,
		"javax/sound/sampled/FloatControl$Type.REVERB_SEND":                        275,
		"javax/sound/sampled/FloatControl$Type.REVERB_RETURN":                      276,
		"javax/sound/sampled/FloatControl$Type.VOLUME":                             277,
		"javax/sound/sampled/FloatControl$Type.PAN":                                278,
		"javax/sound/sampled/FloatControl$Type.BALANCE":                            279,
		"javax/sound/sampled/FloatControl$Type.SAMPLE_RATE":                        280,
		"javax/sound/sampled/EnumControl$Type.REVERB":                              281,
		"javax/sound/midi/Sequencer$SyncMode.INTERNAL_CLOCK":                       282,
		"javax/sound/midi/Sequencer$SyncMode.MIDI_SYNC":                            283,
		"javax/sound/midi/Sequencer$SyncMode.MIDI_TIME_CODE":                       284,
		"javax/sound/midi/Sequencer$SyncMode.NO_SYNC":                              285,
	} {
		staticKinds[k] = fmt.Sprintf("psobj_%d", v)
	}
	addExtraRuntimeDecl("jc_ps_i", "i32", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i32")
	addExtraRuntimeDecl("jc_ps_l", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i32")
	addExtraRuntimeDecl("jc_ps_v", "void", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i32")
	addExtraRuntimeDecl("jc_pss_i", "i32", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i32")
	addExtraRuntimeDecl("jc_pss_l", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i32")
	addExtraRuntimeDecl("jc_pss_v", "void", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i32")
	addExtraRuntimeDecl("jc_ps_static_obj", "i64", "i32")
	addExtraRuntimeDecl("jc_ps_static_str", "i64", "i32")

	reg := func(owner, name, desc, kind string, op int) {
		runKind := kind
		recv := true
		if len(kind) > 1 && kind[0] == 's' {
			recv = false
			runKind = kind[1:]
		}
		sym, ret := "jc_ps_l", "i64"
		switch runKind {
		case "i":
			sym, ret = "jc_ps_i", "i32"
		case "v":
			sym, ret = "jc_ps_v", "void"
		}
		if !recv {
			switch runKind {
			case "i":
				sym = "jc_pss_i"
			case "l":
				sym = "jc_pss_l"
			case "v":
				sym = "jc_pss_v"
			}
		}
		params := make([]string, 0, 16)
		if recv {
			params = append(params, "i64")
		}
		for i := 0; i < 15; i++ {
			params = append(params, "i64")
		}
		extra := make([]string, 0, 15)
		argc := psArgCount(desc)
		for i := argc; i < 14; i++ {
			extra = append(extra, "i64 0")
		}
		extra = append(extra, fmt.Sprintf("i32 %d", op))
		in := &Intrinsic{Sym: sym, Ret: ret, Params: params, Instance: recv, Recv: recv, Requires: psReq, Extra: extra}
		registerRuntimeDecl(in)
		intrinsics[intKey(owner, name, desc)] = in
	}

	reg("javax/print/Doc", "getDocFlavor", "()Ljavax/print/DocFlavor;", "l", 0)
	reg("javax/print/Doc", "getPrintData", "()Ljava/lang/Object;", "l", 1)
	reg("javax/print/Doc", "getAttributes", "()Ljavax/print/attribute/DocAttributeSet;", "l", 2)
	reg("javax/print/Doc", "getReaderForText", "()Ljava/io/Reader;", "l", 3)
	reg("javax/print/Doc", "getStreamForBytes", "()Ljava/io/InputStream;", "l", 4)
	reg("javax/print/SimpleDoc", "<init>", "(Ljava/lang/Object;Ljavax/print/DocFlavor;Ljavax/print/attribute/DocAttributeSet;)V", "v", 5)
	reg("javax/print/SimpleDoc", "getDocFlavor", "()Ljavax/print/DocFlavor;", "l", 6)
	reg("javax/print/SimpleDoc", "getPrintData", "()Ljava/lang/Object;", "l", 7)
	reg("javax/print/SimpleDoc", "getAttributes", "()Ljavax/print/attribute/DocAttributeSet;", "l", 8)
	reg("javax/print/SimpleDoc", "getReaderForText", "()Ljava/io/Reader;", "l", 9)
	reg("javax/print/SimpleDoc", "getStreamForBytes", "()Ljava/io/InputStream;", "l", 10)
	reg("javax/print/MultiDoc", "getDoc", "()Ljavax/print/Doc;", "l", 11)
	reg("javax/print/MultiDoc", "next", "()Ljavax/print/MultiDoc;", "l", 12)
	reg("javax/print/MultiDocPrintJob", "print", "(Ljavax/print/MultiDoc;Ljavax/print/attribute/PrintRequestAttributeSet;)V", "v", 13)
	reg("javax/print/DocFlavor", "<init>", "(Ljava/lang/String;Ljava/lang/String;)V", "v", 14)
	reg("javax/print/DocFlavor$STRING", "<init>", "(Ljava/lang/String;)V", "v", 15)
	reg("javax/print/DocFlavor$BYTE_ARRAY", "<init>", "(Ljava/lang/String;)V", "v", 16)
	reg("javax/print/DocFlavor$INPUT_STREAM", "<init>", "(Ljava/lang/String;)V", "v", 17)
	reg("javax/print/DocFlavor$URL", "<init>", "(Ljava/lang/String;)V", "v", 18)
	reg("javax/print/DocFlavor$CHAR_ARRAY", "<init>", "(Ljava/lang/String;)V", "v", 19)
	reg("javax/print/DocFlavor$READER", "<init>", "(Ljava/lang/String;)V", "v", 20)
	reg("javax/print/DocFlavor$SERVICE_FORMATTED", "<init>", "(Ljava/lang/String;)V", "v", 21)
	reg("javax/print/DocFlavor", "getMimeType", "()Ljava/lang/String;", "l", 22)
	reg("javax/print/DocFlavor", "getMediaType", "()Ljava/lang/String;", "l", 23)
	reg("javax/print/DocFlavor", "getMediaSubtype", "()Ljava/lang/String;", "l", 24)
	reg("javax/print/DocFlavor", "getParameter", "(Ljava/lang/String;)Ljava/lang/String;", "l", 25)
	reg("javax/print/DocFlavor", "getRepresentationClassName", "()Ljava/lang/String;", "l", 26)
	reg("javax/print/DocFlavor", "toString", "()Ljava/lang/String;", "l", 27)
	reg("javax/print/DocFlavor", "hashCode", "()I", "i", 28)
	reg("javax/print/DocFlavor", "equals", "(Ljava/lang/Object;)Z", "i", 29)
	reg("javax/print/PrintService", "getName", "()Ljava/lang/String;", "l", 30)
	reg("javax/print/StreamPrintService", "getName", "()Ljava/lang/String;", "l", 30)
	reg("jc/PSPrintService", "getName", "()Ljava/lang/String;", "l", 30)
	reg("jc/PSStreamPrintService", "getName", "()Ljava/lang/String;", "l", 30)
	reg("javax/print/PrintService", "createPrintJob", "()Ljavax/print/DocPrintJob;", "l", 31)
	reg("javax/print/StreamPrintService", "createPrintJob", "()Ljavax/print/DocPrintJob;", "l", 31)
	reg("jc/PSPrintService", "createPrintJob", "()Ljavax/print/DocPrintJob;", "l", 31)
	reg("jc/PSStreamPrintService", "createPrintJob", "()Ljavax/print/DocPrintJob;", "l", 31)
	reg("javax/print/PrintService", "addPrintServiceAttributeListener", "(Ljavax/print/event/PrintServiceAttributeListener;)V", "v", 32)
	reg("javax/print/StreamPrintService", "addPrintServiceAttributeListener", "(Ljavax/print/event/PrintServiceAttributeListener;)V", "v", 32)
	reg("jc/PSPrintService", "addPrintServiceAttributeListener", "(Ljavax/print/event/PrintServiceAttributeListener;)V", "v", 32)
	reg("jc/PSStreamPrintService", "addPrintServiceAttributeListener", "(Ljavax/print/event/PrintServiceAttributeListener;)V", "v", 32)
	reg("javax/print/PrintService", "removePrintServiceAttributeListener", "(Ljavax/print/event/PrintServiceAttributeListener;)V", "v", 33)
	reg("javax/print/StreamPrintService", "removePrintServiceAttributeListener", "(Ljavax/print/event/PrintServiceAttributeListener;)V", "v", 33)
	reg("jc/PSPrintService", "removePrintServiceAttributeListener", "(Ljavax/print/event/PrintServiceAttributeListener;)V", "v", 33)
	reg("jc/PSStreamPrintService", "removePrintServiceAttributeListener", "(Ljavax/print/event/PrintServiceAttributeListener;)V", "v", 33)
	reg("javax/print/PrintService", "getAttributes", "()Ljavax/print/attribute/PrintServiceAttributeSet;", "l", 34)
	reg("javax/print/StreamPrintService", "getAttributes", "()Ljavax/print/attribute/PrintServiceAttributeSet;", "l", 34)
	reg("jc/PSPrintService", "getAttributes", "()Ljavax/print/attribute/PrintServiceAttributeSet;", "l", 34)
	reg("jc/PSStreamPrintService", "getAttributes", "()Ljavax/print/attribute/PrintServiceAttributeSet;", "l", 34)
	reg("javax/print/PrintService", "getAttribute", "(Ljava/lang/Class;)Ljavax/print/attribute/PrintServiceAttribute;", "l", 35)
	reg("javax/print/StreamPrintService", "getAttribute", "(Ljava/lang/Class;)Ljavax/print/attribute/PrintServiceAttribute;", "l", 35)
	reg("jc/PSPrintService", "getAttribute", "(Ljava/lang/Class;)Ljavax/print/attribute/PrintServiceAttribute;", "l", 35)
	reg("jc/PSStreamPrintService", "getAttribute", "(Ljava/lang/Class;)Ljavax/print/attribute/PrintServiceAttribute;", "l", 35)
	reg("javax/print/PrintService", "getSupportedDocFlavors", "()[Ljavax/print/DocFlavor;", "l", 36)
	reg("javax/print/StreamPrintService", "getSupportedDocFlavors", "()[Ljavax/print/DocFlavor;", "l", 36)
	reg("jc/PSPrintService", "getSupportedDocFlavors", "()[Ljavax/print/DocFlavor;", "l", 36)
	reg("jc/PSStreamPrintService", "getSupportedDocFlavors", "()[Ljavax/print/DocFlavor;", "l", 36)
	reg("javax/print/PrintService", "isDocFlavorSupported", "(Ljavax/print/DocFlavor;)Z", "i", 37)
	reg("javax/print/StreamPrintService", "isDocFlavorSupported", "(Ljavax/print/DocFlavor;)Z", "i", 37)
	reg("jc/PSPrintService", "isDocFlavorSupported", "(Ljavax/print/DocFlavor;)Z", "i", 37)
	reg("jc/PSStreamPrintService", "isDocFlavorSupported", "(Ljavax/print/DocFlavor;)Z", "i", 37)
	reg("javax/print/PrintService", "getSupportedAttributeCategories", "()[Ljava/lang/Class;", "l", 38)
	reg("javax/print/StreamPrintService", "getSupportedAttributeCategories", "()[Ljava/lang/Class;", "l", 38)
	reg("jc/PSPrintService", "getSupportedAttributeCategories", "()[Ljava/lang/Class;", "l", 38)
	reg("jc/PSStreamPrintService", "getSupportedAttributeCategories", "()[Ljava/lang/Class;", "l", 38)
	reg("javax/print/PrintService", "isAttributeCategorySupported", "(Ljava/lang/Class;)Z", "i", 39)
	reg("javax/print/StreamPrintService", "isAttributeCategorySupported", "(Ljava/lang/Class;)Z", "i", 39)
	reg("jc/PSPrintService", "isAttributeCategorySupported", "(Ljava/lang/Class;)Z", "i", 39)
	reg("jc/PSStreamPrintService", "isAttributeCategorySupported", "(Ljava/lang/Class;)Z", "i", 39)
	reg("javax/print/PrintService", "getDefaultAttributeValue", "(Ljava/lang/Class;)Ljava/lang/Object;", "l", 40)
	reg("javax/print/StreamPrintService", "getDefaultAttributeValue", "(Ljava/lang/Class;)Ljava/lang/Object;", "l", 40)
	reg("jc/PSPrintService", "getDefaultAttributeValue", "(Ljava/lang/Class;)Ljava/lang/Object;", "l", 40)
	reg("jc/PSStreamPrintService", "getDefaultAttributeValue", "(Ljava/lang/Class;)Ljava/lang/Object;", "l", 40)
	reg("javax/print/PrintService", "getSupportedAttributeValues", "(Ljava/lang/Class;Ljavax/print/DocFlavor;Ljavax/print/attribute/AttributeSet;)Ljava/lang/Object;", "l", 41)
	reg("javax/print/StreamPrintService", "getSupportedAttributeValues", "(Ljava/lang/Class;Ljavax/print/DocFlavor;Ljavax/print/attribute/AttributeSet;)Ljava/lang/Object;", "l", 41)
	reg("jc/PSPrintService", "getSupportedAttributeValues", "(Ljava/lang/Class;Ljavax/print/DocFlavor;Ljavax/print/attribute/AttributeSet;)Ljava/lang/Object;", "l", 41)
	reg("jc/PSStreamPrintService", "getSupportedAttributeValues", "(Ljava/lang/Class;Ljavax/print/DocFlavor;Ljavax/print/attribute/AttributeSet;)Ljava/lang/Object;", "l", 41)
	reg("javax/print/PrintService", "isAttributeValueSupported", "(Ljavax/print/attribute/Attribute;Ljavax/print/DocFlavor;Ljavax/print/attribute/AttributeSet;)Z", "i", 42)
	reg("javax/print/StreamPrintService", "isAttributeValueSupported", "(Ljavax/print/attribute/Attribute;Ljavax/print/DocFlavor;Ljavax/print/attribute/AttributeSet;)Z", "i", 42)
	reg("jc/PSPrintService", "isAttributeValueSupported", "(Ljavax/print/attribute/Attribute;Ljavax/print/DocFlavor;Ljavax/print/attribute/AttributeSet;)Z", "i", 42)
	reg("jc/PSStreamPrintService", "isAttributeValueSupported", "(Ljavax/print/attribute/Attribute;Ljavax/print/DocFlavor;Ljavax/print/attribute/AttributeSet;)Z", "i", 42)
	reg("javax/print/PrintService", "getUnsupportedAttributes", "(Ljavax/print/DocFlavor;Ljavax/print/attribute/AttributeSet;)Ljavax/print/attribute/AttributeSet;", "l", 43)
	reg("javax/print/StreamPrintService", "getUnsupportedAttributes", "(Ljavax/print/DocFlavor;Ljavax/print/attribute/AttributeSet;)Ljavax/print/attribute/AttributeSet;", "l", 43)
	reg("jc/PSPrintService", "getUnsupportedAttributes", "(Ljavax/print/DocFlavor;Ljavax/print/attribute/AttributeSet;)Ljavax/print/attribute/AttributeSet;", "l", 43)
	reg("jc/PSStreamPrintService", "getUnsupportedAttributes", "(Ljavax/print/DocFlavor;Ljavax/print/attribute/AttributeSet;)Ljavax/print/attribute/AttributeSet;", "l", 43)
	reg("javax/print/PrintService", "getServiceUIFactory", "()Ljavax/print/ServiceUIFactory;", "l", 44)
	reg("javax/print/StreamPrintService", "getServiceUIFactory", "()Ljavax/print/ServiceUIFactory;", "l", 44)
	reg("jc/PSPrintService", "getServiceUIFactory", "()Ljavax/print/ServiceUIFactory;", "l", 44)
	reg("jc/PSStreamPrintService", "getServiceUIFactory", "()Ljavax/print/ServiceUIFactory;", "l", 44)
	reg("javax/print/PrintService", "equals", "(Ljava/lang/Object;)Z", "i", 45)
	reg("javax/print/StreamPrintService", "equals", "(Ljava/lang/Object;)Z", "i", 45)
	reg("jc/PSPrintService", "equals", "(Ljava/lang/Object;)Z", "i", 45)
	reg("jc/PSStreamPrintService", "equals", "(Ljava/lang/Object;)Z", "i", 45)
	reg("javax/print/PrintService", "hashCode", "()I", "i", 46)
	reg("javax/print/StreamPrintService", "hashCode", "()I", "i", 46)
	reg("jc/PSPrintService", "hashCode", "()I", "i", 46)
	reg("jc/PSStreamPrintService", "hashCode", "()I", "i", 46)
	reg("javax/print/DocPrintJob", "getPrintService", "()Ljavax/print/PrintService;", "l", 47)
	reg("jc/PSDocPrintJob", "getPrintService", "()Ljavax/print/PrintService;", "l", 47)
	reg("javax/print/DocPrintJob", "getAttributes", "()Ljavax/print/attribute/PrintJobAttributeSet;", "l", 48)
	reg("jc/PSDocPrintJob", "getAttributes", "()Ljavax/print/attribute/PrintJobAttributeSet;", "l", 48)
	reg("javax/print/DocPrintJob", "addPrintJobListener", "(Ljavax/print/event/PrintJobListener;)V", "v", 49)
	reg("jc/PSDocPrintJob", "addPrintJobListener", "(Ljavax/print/event/PrintJobListener;)V", "v", 49)
	reg("javax/print/DocPrintJob", "removePrintJobListener", "(Ljavax/print/event/PrintJobListener;)V", "v", 50)
	reg("jc/PSDocPrintJob", "removePrintJobListener", "(Ljavax/print/event/PrintJobListener;)V", "v", 50)
	reg("javax/print/DocPrintJob", "addPrintJobAttributeListener", "(Ljavax/print/event/PrintJobAttributeListener;Ljavax/print/attribute/PrintJobAttributeSet;)V", "v", 51)
	reg("jc/PSDocPrintJob", "addPrintJobAttributeListener", "(Ljavax/print/event/PrintJobAttributeListener;Ljavax/print/attribute/PrintJobAttributeSet;)V", "v", 51)
	reg("javax/print/DocPrintJob", "removePrintJobAttributeListener", "(Ljavax/print/event/PrintJobAttributeListener;)V", "v", 52)
	reg("jc/PSDocPrintJob", "removePrintJobAttributeListener", "(Ljavax/print/event/PrintJobAttributeListener;)V", "v", 52)
	reg("javax/print/DocPrintJob", "print", "(Ljavax/print/Doc;Ljavax/print/attribute/PrintRequestAttributeSet;)V", "v", 53)
	reg("jc/PSDocPrintJob", "print", "(Ljavax/print/Doc;Ljavax/print/attribute/PrintRequestAttributeSet;)V", "v", 53)
	reg("javax/print/MultiDocPrintService", "createMultiDocPrintJob", "()Ljavax/print/MultiDocPrintJob;", "l", 54)
	reg("javax/print/StreamPrintService", "<init>", "(Ljava/io/OutputStream;)V", "v", 55)
	reg("javax/print/StreamPrintService", "getOutputStream", "()Ljava/io/OutputStream;", "l", 56)
	reg("javax/print/StreamPrintService", "getOutputFormat", "()Ljava/lang/String;", "l", 57)
	reg("jc/PSStreamPrintService", "getOutputFormat", "()Ljava/lang/String;", "l", 57)
	reg("javax/print/StreamPrintService", "dispose", "()V", "v", 58)
	reg("jc/PSStreamPrintService", "dispose", "()V", "v", 58)
	reg("javax/print/StreamPrintService", "isDisposed", "()Z", "i", 59)
	reg("jc/PSStreamPrintService", "isDisposed", "()Z", "i", 59)
	reg("javax/print/StreamPrintServiceFactory", "<init>", "()V", "v", 60)
	reg("jc/PSStreamPrintServiceFactory", "<init>", "()V", "v", 60)
	reg("javax/print/StreamPrintServiceFactory", "lookupStreamPrintServiceFactories", "(Ljavax/print/DocFlavor;Ljava/lang/String;)[Ljavax/print/StreamPrintServiceFactory;", "sl", 61)
	reg("javax/print/StreamPrintServiceFactory", "getOutputFormat", "()Ljava/lang/String;", "l", 62)
	reg("jc/PSStreamPrintServiceFactory", "getOutputFormat", "()Ljava/lang/String;", "l", 62)
	reg("javax/print/StreamPrintServiceFactory", "getSupportedDocFlavors", "()[Ljavax/print/DocFlavor;", "l", 63)
	reg("jc/PSStreamPrintServiceFactory", "getSupportedDocFlavors", "()[Ljavax/print/DocFlavor;", "l", 63)
	reg("javax/print/StreamPrintServiceFactory", "getPrintService", "(Ljava/io/OutputStream;)Ljavax/print/StreamPrintService;", "l", 64)
	reg("jc/PSStreamPrintServiceFactory", "getPrintService", "(Ljava/io/OutputStream;)Ljavax/print/StreamPrintService;", "l", 64)
	reg("javax/print/PrintServiceLookup", "<init>", "()V", "v", 65)
	reg("javax/print/PrintServiceLookup", "lookupPrintServices", "(Ljavax/print/DocFlavor;Ljavax/print/attribute/AttributeSet;)[Ljavax/print/PrintService;", "sl", 66)
	reg("javax/print/PrintServiceLookup", "lookupMultiDocPrintServices", "([Ljavax/print/DocFlavor;Ljavax/print/attribute/AttributeSet;)[Ljavax/print/MultiDocPrintService;", "sl", 67)
	reg("javax/print/PrintServiceLookup", "lookupDefaultPrintService", "()Ljavax/print/PrintService;", "sl", 68)
	reg("javax/print/PrintServiceLookup", "registerServiceProvider", "(Ljavax/print/PrintServiceLookup;)Z", "si", 69)
	reg("javax/print/PrintServiceLookup", "registerService", "(Ljavax/print/PrintService;)Z", "si", 70)
	reg("javax/print/PrintServiceLookup", "getPrintServices", "(Ljavax/print/DocFlavor;Ljavax/print/attribute/AttributeSet;)[Ljavax/print/PrintService;", "l", 71)
	reg("javax/print/PrintServiceLookup", "getPrintServices", "()[Ljavax/print/PrintService;", "l", 72)
	reg("javax/print/PrintServiceLookup", "getMultiDocPrintServices", "([Ljavax/print/DocFlavor;Ljavax/print/attribute/AttributeSet;)[Ljavax/print/MultiDocPrintService;", "l", 73)
	reg("javax/print/PrintServiceLookup", "getDefaultPrintService", "()Ljavax/print/PrintService;", "l", 74)
	reg("javax/print/ServiceUIFactory", "<init>", "()V", "v", 75)
	reg("javax/print/ServiceUIFactory", "getUI", "(ILjava/lang/String;)Ljava/lang/Object;", "l", 76)
	reg("javax/print/PrintException", "<init>", "()V", "v", 77)
	reg("javax/print/PrintException", "<init>", "(Ljava/lang/String;)V", "v", 78)
	reg("javax/print/PrintException", "<init>", "(Ljava/lang/Exception;)V", "v", 79)
	reg("javax/print/PrintException", "<init>", "(Ljava/lang/String;Ljava/lang/Exception;)V", "v", 80)
	reg("javax/print/PrintException", "getException", "()Ljava/lang/Exception;", "l", 81)
	reg("javax/print/attribute/Attribute", "getName", "()Ljava/lang/String;", "l", 82)
	reg("javax/print/attribute/Attribute", "getCategory", "()Ljava/lang/Class;", "l", 83)
	reg("javax/print/attribute/AttributeSet", "get", "(Ljava/lang/Class;)Ljavax/print/attribute/Attribute;", "l", 84)
	reg("javax/print/attribute/DocAttributeSet", "get", "(Ljava/lang/Class;)Ljavax/print/attribute/Attribute;", "l", 84)
	reg("javax/print/attribute/PrintJobAttributeSet", "get", "(Ljava/lang/Class;)Ljavax/print/attribute/Attribute;", "l", 84)
	reg("javax/print/attribute/PrintRequestAttributeSet", "get", "(Ljava/lang/Class;)Ljavax/print/attribute/Attribute;", "l", 84)
	reg("javax/print/attribute/PrintServiceAttributeSet", "get", "(Ljava/lang/Class;)Ljavax/print/attribute/Attribute;", "l", 84)
	reg("javax/print/attribute/HashAttributeSet", "get", "(Ljava/lang/Class;)Ljavax/print/attribute/Attribute;", "l", 84)
	reg("javax/print/attribute/HashDocAttributeSet", "get", "(Ljava/lang/Class;)Ljavax/print/attribute/Attribute;", "l", 84)
	reg("javax/print/attribute/HashPrintJobAttributeSet", "get", "(Ljava/lang/Class;)Ljavax/print/attribute/Attribute;", "l", 84)
	reg("javax/print/attribute/HashPrintRequestAttributeSet", "get", "(Ljava/lang/Class;)Ljavax/print/attribute/Attribute;", "l", 84)
	reg("javax/print/attribute/HashPrintServiceAttributeSet", "get", "(Ljava/lang/Class;)Ljavax/print/attribute/Attribute;", "l", 84)
	reg("javax/print/attribute/AttributeSet", "add", "(Ljavax/print/attribute/Attribute;)Z", "i", 85)
	reg("javax/print/attribute/DocAttributeSet", "add", "(Ljavax/print/attribute/Attribute;)Z", "i", 85)
	reg("javax/print/attribute/PrintJobAttributeSet", "add", "(Ljavax/print/attribute/Attribute;)Z", "i", 85)
	reg("javax/print/attribute/PrintRequestAttributeSet", "add", "(Ljavax/print/attribute/Attribute;)Z", "i", 85)
	reg("javax/print/attribute/PrintServiceAttributeSet", "add", "(Ljavax/print/attribute/Attribute;)Z", "i", 85)
	reg("javax/print/attribute/HashAttributeSet", "add", "(Ljavax/print/attribute/Attribute;)Z", "i", 85)
	reg("javax/print/attribute/HashDocAttributeSet", "add", "(Ljavax/print/attribute/Attribute;)Z", "i", 85)
	reg("javax/print/attribute/HashPrintJobAttributeSet", "add", "(Ljavax/print/attribute/Attribute;)Z", "i", 85)
	reg("javax/print/attribute/HashPrintRequestAttributeSet", "add", "(Ljavax/print/attribute/Attribute;)Z", "i", 85)
	reg("javax/print/attribute/HashPrintServiceAttributeSet", "add", "(Ljavax/print/attribute/Attribute;)Z", "i", 85)
	reg("javax/print/attribute/AttributeSet", "remove", "(Ljava/lang/Class;)Z", "i", 86)
	reg("javax/print/attribute/DocAttributeSet", "remove", "(Ljava/lang/Class;)Z", "i", 86)
	reg("javax/print/attribute/PrintJobAttributeSet", "remove", "(Ljava/lang/Class;)Z", "i", 86)
	reg("javax/print/attribute/PrintRequestAttributeSet", "remove", "(Ljava/lang/Class;)Z", "i", 86)
	reg("javax/print/attribute/PrintServiceAttributeSet", "remove", "(Ljava/lang/Class;)Z", "i", 86)
	reg("javax/print/attribute/HashAttributeSet", "remove", "(Ljava/lang/Class;)Z", "i", 86)
	reg("javax/print/attribute/HashDocAttributeSet", "remove", "(Ljava/lang/Class;)Z", "i", 86)
	reg("javax/print/attribute/HashPrintJobAttributeSet", "remove", "(Ljava/lang/Class;)Z", "i", 86)
	reg("javax/print/attribute/HashPrintRequestAttributeSet", "remove", "(Ljava/lang/Class;)Z", "i", 86)
	reg("javax/print/attribute/HashPrintServiceAttributeSet", "remove", "(Ljava/lang/Class;)Z", "i", 86)
	reg("javax/print/attribute/AttributeSet", "remove", "(Ljavax/print/attribute/Attribute;)Z", "i", 87)
	reg("javax/print/attribute/DocAttributeSet", "remove", "(Ljavax/print/attribute/Attribute;)Z", "i", 87)
	reg("javax/print/attribute/PrintJobAttributeSet", "remove", "(Ljavax/print/attribute/Attribute;)Z", "i", 87)
	reg("javax/print/attribute/PrintRequestAttributeSet", "remove", "(Ljavax/print/attribute/Attribute;)Z", "i", 87)
	reg("javax/print/attribute/PrintServiceAttributeSet", "remove", "(Ljavax/print/attribute/Attribute;)Z", "i", 87)
	reg("javax/print/attribute/HashAttributeSet", "remove", "(Ljavax/print/attribute/Attribute;)Z", "i", 87)
	reg("javax/print/attribute/HashDocAttributeSet", "remove", "(Ljavax/print/attribute/Attribute;)Z", "i", 87)
	reg("javax/print/attribute/HashPrintJobAttributeSet", "remove", "(Ljavax/print/attribute/Attribute;)Z", "i", 87)
	reg("javax/print/attribute/HashPrintRequestAttributeSet", "remove", "(Ljavax/print/attribute/Attribute;)Z", "i", 87)
	reg("javax/print/attribute/HashPrintServiceAttributeSet", "remove", "(Ljavax/print/attribute/Attribute;)Z", "i", 87)
	reg("javax/print/attribute/AttributeSet", "containsKey", "(Ljava/lang/Class;)Z", "i", 88)
	reg("javax/print/attribute/DocAttributeSet", "containsKey", "(Ljava/lang/Class;)Z", "i", 88)
	reg("javax/print/attribute/PrintJobAttributeSet", "containsKey", "(Ljava/lang/Class;)Z", "i", 88)
	reg("javax/print/attribute/PrintRequestAttributeSet", "containsKey", "(Ljava/lang/Class;)Z", "i", 88)
	reg("javax/print/attribute/PrintServiceAttributeSet", "containsKey", "(Ljava/lang/Class;)Z", "i", 88)
	reg("javax/print/attribute/HashAttributeSet", "containsKey", "(Ljava/lang/Class;)Z", "i", 88)
	reg("javax/print/attribute/HashDocAttributeSet", "containsKey", "(Ljava/lang/Class;)Z", "i", 88)
	reg("javax/print/attribute/HashPrintJobAttributeSet", "containsKey", "(Ljava/lang/Class;)Z", "i", 88)
	reg("javax/print/attribute/HashPrintRequestAttributeSet", "containsKey", "(Ljava/lang/Class;)Z", "i", 88)
	reg("javax/print/attribute/HashPrintServiceAttributeSet", "containsKey", "(Ljava/lang/Class;)Z", "i", 88)
	reg("javax/print/attribute/AttributeSet", "containsValue", "(Ljavax/print/attribute/Attribute;)Z", "i", 89)
	reg("javax/print/attribute/DocAttributeSet", "containsValue", "(Ljavax/print/attribute/Attribute;)Z", "i", 89)
	reg("javax/print/attribute/PrintJobAttributeSet", "containsValue", "(Ljavax/print/attribute/Attribute;)Z", "i", 89)
	reg("javax/print/attribute/PrintRequestAttributeSet", "containsValue", "(Ljavax/print/attribute/Attribute;)Z", "i", 89)
	reg("javax/print/attribute/PrintServiceAttributeSet", "containsValue", "(Ljavax/print/attribute/Attribute;)Z", "i", 89)
	reg("javax/print/attribute/HashAttributeSet", "containsValue", "(Ljavax/print/attribute/Attribute;)Z", "i", 89)
	reg("javax/print/attribute/HashDocAttributeSet", "containsValue", "(Ljavax/print/attribute/Attribute;)Z", "i", 89)
	reg("javax/print/attribute/HashPrintJobAttributeSet", "containsValue", "(Ljavax/print/attribute/Attribute;)Z", "i", 89)
	reg("javax/print/attribute/HashPrintRequestAttributeSet", "containsValue", "(Ljavax/print/attribute/Attribute;)Z", "i", 89)
	reg("javax/print/attribute/HashPrintServiceAttributeSet", "containsValue", "(Ljavax/print/attribute/Attribute;)Z", "i", 89)
	reg("javax/print/attribute/AttributeSet", "addAll", "(Ljavax/print/attribute/AttributeSet;)Z", "i", 90)
	reg("javax/print/attribute/DocAttributeSet", "addAll", "(Ljavax/print/attribute/AttributeSet;)Z", "i", 90)
	reg("javax/print/attribute/PrintJobAttributeSet", "addAll", "(Ljavax/print/attribute/AttributeSet;)Z", "i", 90)
	reg("javax/print/attribute/PrintRequestAttributeSet", "addAll", "(Ljavax/print/attribute/AttributeSet;)Z", "i", 90)
	reg("javax/print/attribute/PrintServiceAttributeSet", "addAll", "(Ljavax/print/attribute/AttributeSet;)Z", "i", 90)
	reg("javax/print/attribute/HashAttributeSet", "addAll", "(Ljavax/print/attribute/AttributeSet;)Z", "i", 90)
	reg("javax/print/attribute/HashDocAttributeSet", "addAll", "(Ljavax/print/attribute/AttributeSet;)Z", "i", 90)
	reg("javax/print/attribute/HashPrintJobAttributeSet", "addAll", "(Ljavax/print/attribute/AttributeSet;)Z", "i", 90)
	reg("javax/print/attribute/HashPrintRequestAttributeSet", "addAll", "(Ljavax/print/attribute/AttributeSet;)Z", "i", 90)
	reg("javax/print/attribute/HashPrintServiceAttributeSet", "addAll", "(Ljavax/print/attribute/AttributeSet;)Z", "i", 90)
	reg("javax/print/attribute/AttributeSet", "size", "()I", "i", 91)
	reg("javax/print/attribute/DocAttributeSet", "size", "()I", "i", 91)
	reg("javax/print/attribute/PrintJobAttributeSet", "size", "()I", "i", 91)
	reg("javax/print/attribute/PrintRequestAttributeSet", "size", "()I", "i", 91)
	reg("javax/print/attribute/PrintServiceAttributeSet", "size", "()I", "i", 91)
	reg("javax/print/attribute/HashAttributeSet", "size", "()I", "i", 91)
	reg("javax/print/attribute/HashDocAttributeSet", "size", "()I", "i", 91)
	reg("javax/print/attribute/HashPrintJobAttributeSet", "size", "()I", "i", 91)
	reg("javax/print/attribute/HashPrintRequestAttributeSet", "size", "()I", "i", 91)
	reg("javax/print/attribute/HashPrintServiceAttributeSet", "size", "()I", "i", 91)
	reg("javax/print/attribute/AttributeSet", "toArray", "()[Ljavax/print/attribute/Attribute;", "l", 92)
	reg("javax/print/attribute/DocAttributeSet", "toArray", "()[Ljavax/print/attribute/Attribute;", "l", 92)
	reg("javax/print/attribute/PrintJobAttributeSet", "toArray", "()[Ljavax/print/attribute/Attribute;", "l", 92)
	reg("javax/print/attribute/PrintRequestAttributeSet", "toArray", "()[Ljavax/print/attribute/Attribute;", "l", 92)
	reg("javax/print/attribute/PrintServiceAttributeSet", "toArray", "()[Ljavax/print/attribute/Attribute;", "l", 92)
	reg("javax/print/attribute/HashAttributeSet", "toArray", "()[Ljavax/print/attribute/Attribute;", "l", 92)
	reg("javax/print/attribute/HashDocAttributeSet", "toArray", "()[Ljavax/print/attribute/Attribute;", "l", 92)
	reg("javax/print/attribute/HashPrintJobAttributeSet", "toArray", "()[Ljavax/print/attribute/Attribute;", "l", 92)
	reg("javax/print/attribute/HashPrintRequestAttributeSet", "toArray", "()[Ljavax/print/attribute/Attribute;", "l", 92)
	reg("javax/print/attribute/HashPrintServiceAttributeSet", "toArray", "()[Ljavax/print/attribute/Attribute;", "l", 92)
	reg("javax/print/attribute/AttributeSet", "clear", "()V", "v", 93)
	reg("javax/print/attribute/DocAttributeSet", "clear", "()V", "v", 93)
	reg("javax/print/attribute/PrintJobAttributeSet", "clear", "()V", "v", 93)
	reg("javax/print/attribute/PrintRequestAttributeSet", "clear", "()V", "v", 93)
	reg("javax/print/attribute/PrintServiceAttributeSet", "clear", "()V", "v", 93)
	reg("javax/print/attribute/HashAttributeSet", "clear", "()V", "v", 93)
	reg("javax/print/attribute/HashDocAttributeSet", "clear", "()V", "v", 93)
	reg("javax/print/attribute/HashPrintJobAttributeSet", "clear", "()V", "v", 93)
	reg("javax/print/attribute/HashPrintRequestAttributeSet", "clear", "()V", "v", 93)
	reg("javax/print/attribute/HashPrintServiceAttributeSet", "clear", "()V", "v", 93)
	reg("javax/print/attribute/AttributeSet", "isEmpty", "()Z", "i", 94)
	reg("javax/print/attribute/DocAttributeSet", "isEmpty", "()Z", "i", 94)
	reg("javax/print/attribute/PrintJobAttributeSet", "isEmpty", "()Z", "i", 94)
	reg("javax/print/attribute/PrintRequestAttributeSet", "isEmpty", "()Z", "i", 94)
	reg("javax/print/attribute/PrintServiceAttributeSet", "isEmpty", "()Z", "i", 94)
	reg("javax/print/attribute/HashAttributeSet", "isEmpty", "()Z", "i", 94)
	reg("javax/print/attribute/HashDocAttributeSet", "isEmpty", "()Z", "i", 94)
	reg("javax/print/attribute/HashPrintJobAttributeSet", "isEmpty", "()Z", "i", 94)
	reg("javax/print/attribute/HashPrintRequestAttributeSet", "isEmpty", "()Z", "i", 94)
	reg("javax/print/attribute/HashPrintServiceAttributeSet", "isEmpty", "()Z", "i", 94)
	reg("javax/print/attribute/AttributeSet", "equals", "(Ljava/lang/Object;)Z", "i", 95)
	reg("javax/print/attribute/DocAttributeSet", "equals", "(Ljava/lang/Object;)Z", "i", 95)
	reg("javax/print/attribute/PrintJobAttributeSet", "equals", "(Ljava/lang/Object;)Z", "i", 95)
	reg("javax/print/attribute/PrintRequestAttributeSet", "equals", "(Ljava/lang/Object;)Z", "i", 95)
	reg("javax/print/attribute/PrintServiceAttributeSet", "equals", "(Ljava/lang/Object;)Z", "i", 95)
	reg("javax/print/attribute/HashAttributeSet", "equals", "(Ljava/lang/Object;)Z", "i", 95)
	reg("javax/print/attribute/HashDocAttributeSet", "equals", "(Ljava/lang/Object;)Z", "i", 95)
	reg("javax/print/attribute/HashPrintJobAttributeSet", "equals", "(Ljava/lang/Object;)Z", "i", 95)
	reg("javax/print/attribute/HashPrintRequestAttributeSet", "equals", "(Ljava/lang/Object;)Z", "i", 95)
	reg("javax/print/attribute/HashPrintServiceAttributeSet", "equals", "(Ljava/lang/Object;)Z", "i", 95)
	reg("javax/print/attribute/AttributeSet", "hashCode", "()I", "i", 96)
	reg("javax/print/attribute/DocAttributeSet", "hashCode", "()I", "i", 96)
	reg("javax/print/attribute/PrintJobAttributeSet", "hashCode", "()I", "i", 96)
	reg("javax/print/attribute/PrintRequestAttributeSet", "hashCode", "()I", "i", 96)
	reg("javax/print/attribute/PrintServiceAttributeSet", "hashCode", "()I", "i", 96)
	reg("javax/print/attribute/HashAttributeSet", "hashCode", "()I", "i", 96)
	reg("javax/print/attribute/HashDocAttributeSet", "hashCode", "()I", "i", 96)
	reg("javax/print/attribute/HashPrintJobAttributeSet", "hashCode", "()I", "i", 96)
	reg("javax/print/attribute/HashPrintRequestAttributeSet", "hashCode", "()I", "i", 96)
	reg("javax/print/attribute/HashPrintServiceAttributeSet", "hashCode", "()I", "i", 96)
	reg("javax/print/attribute/HashAttributeSet", "<init>", "()V", "v", 97)
	reg("javax/print/attribute/HashDocAttributeSet", "<init>", "()V", "v", 97)
	reg("javax/print/attribute/HashPrintJobAttributeSet", "<init>", "()V", "v", 97)
	reg("javax/print/attribute/HashPrintRequestAttributeSet", "<init>", "()V", "v", 97)
	reg("javax/print/attribute/HashPrintServiceAttributeSet", "<init>", "()V", "v", 97)
	reg("javax/print/attribute/HashAttributeSet", "<init>", "(Ljavax/print/attribute/Attribute;)V", "v", 98)
	reg("javax/print/attribute/HashDocAttributeSet", "<init>", "(Ljavax/print/attribute/Attribute;)V", "v", 98)
	reg("javax/print/attribute/HashPrintJobAttributeSet", "<init>", "(Ljavax/print/attribute/Attribute;)V", "v", 98)
	reg("javax/print/attribute/HashPrintRequestAttributeSet", "<init>", "(Ljavax/print/attribute/Attribute;)V", "v", 98)
	reg("javax/print/attribute/HashPrintServiceAttributeSet", "<init>", "(Ljavax/print/attribute/Attribute;)V", "v", 98)
	reg("javax/print/attribute/HashAttributeSet", "<init>", "(Ljavax/print/attribute/AttributeSet;)V", "v", 99)
	reg("javax/print/attribute/HashDocAttributeSet", "<init>", "(Ljavax/print/attribute/AttributeSet;)V", "v", 99)
	reg("javax/print/attribute/HashPrintJobAttributeSet", "<init>", "(Ljavax/print/attribute/AttributeSet;)V", "v", 99)
	reg("javax/print/attribute/HashPrintRequestAttributeSet", "<init>", "(Ljavax/print/attribute/AttributeSet;)V", "v", 99)
	reg("javax/print/attribute/HashPrintServiceAttributeSet", "<init>", "(Ljavax/print/attribute/AttributeSet;)V", "v", 99)
	reg("javax/print/attribute/HashAttributeSet", "<init>", "([Ljavax/print/attribute/Attribute;)V", "v", 100)
	reg("javax/print/attribute/HashDocAttributeSet", "<init>", "([Ljavax/print/attribute/Attribute;)V", "v", 100)
	reg("javax/print/attribute/HashPrintJobAttributeSet", "<init>", "([Ljavax/print/attribute/Attribute;)V", "v", 100)
	reg("javax/print/attribute/HashPrintRequestAttributeSet", "<init>", "([Ljavax/print/attribute/Attribute;)V", "v", 100)
	reg("javax/print/attribute/HashPrintServiceAttributeSet", "<init>", "([Ljavax/print/attribute/Attribute;)V", "v", 100)
	reg("javax/print/attribute/HashAttributeSet", "<init>", "(Ljavax/print/attribute/Attribute;Ljava/lang/Class;)V", "v", 101)
	reg("javax/print/attribute/HashDocAttributeSet", "<init>", "(Ljavax/print/attribute/Attribute;Ljava/lang/Class;)V", "v", 101)
	reg("javax/print/attribute/HashPrintJobAttributeSet", "<init>", "(Ljavax/print/attribute/Attribute;Ljava/lang/Class;)V", "v", 101)
	reg("javax/print/attribute/HashPrintRequestAttributeSet", "<init>", "(Ljavax/print/attribute/Attribute;Ljava/lang/Class;)V", "v", 101)
	reg("javax/print/attribute/HashPrintServiceAttributeSet", "<init>", "(Ljavax/print/attribute/Attribute;Ljava/lang/Class;)V", "v", 101)
	reg("javax/print/attribute/HashAttributeSet", "<init>", "(Ljava/lang/Class;)V", "v", 102)
	reg("javax/print/attribute/HashDocAttributeSet", "<init>", "(Ljava/lang/Class;)V", "v", 102)
	reg("javax/print/attribute/HashPrintJobAttributeSet", "<init>", "(Ljava/lang/Class;)V", "v", 102)
	reg("javax/print/attribute/HashPrintRequestAttributeSet", "<init>", "(Ljava/lang/Class;)V", "v", 102)
	reg("javax/print/attribute/HashPrintServiceAttributeSet", "<init>", "(Ljava/lang/Class;)V", "v", 102)
	reg("javax/print/attribute/HashAttributeSet", "<init>", "([Ljavax/print/attribute/Attribute;Ljava/lang/Class;)V", "v", 103)
	reg("javax/print/attribute/HashDocAttributeSet", "<init>", "([Ljavax/print/attribute/Attribute;Ljava/lang/Class;)V", "v", 103)
	reg("javax/print/attribute/HashPrintJobAttributeSet", "<init>", "([Ljavax/print/attribute/Attribute;Ljava/lang/Class;)V", "v", 103)
	reg("javax/print/attribute/HashPrintRequestAttributeSet", "<init>", "([Ljavax/print/attribute/Attribute;Ljava/lang/Class;)V", "v", 103)
	reg("javax/print/attribute/HashPrintServiceAttributeSet", "<init>", "([Ljavax/print/attribute/Attribute;Ljava/lang/Class;)V", "v", 103)
	reg("javax/print/attribute/HashAttributeSet", "<init>", "(Ljavax/print/attribute/AttributeSet;Ljava/lang/Class;)V", "v", 104)
	reg("javax/print/attribute/HashDocAttributeSet", "<init>", "(Ljavax/print/attribute/AttributeSet;Ljava/lang/Class;)V", "v", 104)
	reg("javax/print/attribute/HashPrintJobAttributeSet", "<init>", "(Ljavax/print/attribute/AttributeSet;Ljava/lang/Class;)V", "v", 104)
	reg("javax/print/attribute/HashPrintRequestAttributeSet", "<init>", "(Ljavax/print/attribute/AttributeSet;Ljava/lang/Class;)V", "v", 104)
	reg("javax/print/attribute/HashPrintServiceAttributeSet", "<init>", "(Ljavax/print/attribute/AttributeSet;Ljava/lang/Class;)V", "v", 104)
	reg("javax/print/attribute/HashPrintRequestAttributeSet", "<init>", "(Ljavax/print/attribute/PrintRequestAttribute;)V", "v", 98)
	reg("javax/print/attribute/HashPrintRequestAttributeSet", "<init>", "([Ljavax/print/attribute/PrintRequestAttribute;)V", "v", 105)
	reg("javax/print/attribute/HashPrintRequestAttributeSet", "<init>", "(Ljavax/print/attribute/PrintRequestAttributeSet;)V", "v", 99)
	reg("javax/print/attribute/HashDocAttributeSet", "<init>", "(Ljavax/print/attribute/DocAttribute;)V", "v", 98)
	reg("javax/print/attribute/HashDocAttributeSet", "<init>", "([Ljavax/print/attribute/DocAttribute;)V", "v", 105)
	reg("javax/print/attribute/HashDocAttributeSet", "<init>", "(Ljavax/print/attribute/DocAttributeSet;)V", "v", 99)
	reg("javax/print/attribute/HashPrintJobAttributeSet", "<init>", "(Ljavax/print/attribute/PrintJobAttribute;)V", "v", 98)
	reg("javax/print/attribute/HashPrintJobAttributeSet", "<init>", "([Ljavax/print/attribute/PrintJobAttribute;)V", "v", 105)
	reg("javax/print/attribute/HashPrintJobAttributeSet", "<init>", "(Ljavax/print/attribute/PrintJobAttributeSet;)V", "v", 99)
	reg("javax/print/attribute/HashPrintServiceAttributeSet", "<init>", "(Ljavax/print/attribute/PrintServiceAttribute;)V", "v", 98)
	reg("javax/print/attribute/HashPrintServiceAttributeSet", "<init>", "([Ljavax/print/attribute/PrintServiceAttribute;)V", "v", 105)
	reg("javax/print/attribute/HashPrintServiceAttributeSet", "<init>", "(Ljavax/print/attribute/PrintServiceAttributeSet;)V", "v", 99)
	reg("javax/print/attribute/HashAttributeSet", "clone", "()Ljava/lang/Object;", "l", 106)
	reg("javax/print/attribute/IntegerSyntax", "<init>", "(I)V", "v", 107)
	reg("javax/print/attribute/standard/Copies", "<init>", "(I)V", "v", 107)
	reg("javax/print/attribute/standard/JobPriority", "<init>", "(I)V", "v", 107)
	reg("javax/print/attribute/standard/JobImpressions", "<init>", "(I)V", "v", 107)
	reg("javax/print/attribute/standard/JobMediaSheets", "<init>", "(I)V", "v", 107)
	reg("javax/print/attribute/standard/NumberOfDocuments", "<init>", "(I)V", "v", 107)
	reg("javax/print/attribute/standard/NumberOfInterveningJobs", "<init>", "(I)V", "v", 107)
	reg("javax/print/attribute/standard/QueuedJobCount", "<init>", "(I)V", "v", 107)
	reg("javax/print/attribute/standard/JobImpressionsCompleted", "<init>", "(I)V", "v", 107)
	reg("javax/print/attribute/IntegerSyntax", "<init>", "(III)V", "v", 108)
	reg("javax/print/attribute/IntegerSyntax", "getValue", "()I", "i", 109)
	reg("javax/print/attribute/standard/Copies", "getValue", "()I", "i", 109)
	reg("javax/print/attribute/standard/JobPriority", "getValue", "()I", "i", 109)
	reg("javax/print/attribute/standard/JobImpressions", "getValue", "()I", "i", 109)
	reg("javax/print/attribute/standard/JobMediaSheets", "getValue", "()I", "i", 109)
	reg("javax/print/attribute/standard/NumberOfDocuments", "getValue", "()I", "i", 109)
	reg("javax/print/attribute/standard/NumberOfInterveningJobs", "getValue", "()I", "i", 109)
	reg("javax/print/attribute/standard/QueuedJobCount", "getValue", "()I", "i", 109)
	reg("javax/print/attribute/standard/JobImpressionsCompleted", "getValue", "()I", "i", 109)
	reg("javax/print/attribute/IntegerSyntax", "equals", "(Ljava/lang/Object;)Z", "i", 110)
	reg("javax/print/attribute/standard/Copies", "equals", "(Ljava/lang/Object;)Z", "i", 110)
	reg("javax/print/attribute/standard/JobPriority", "equals", "(Ljava/lang/Object;)Z", "i", 110)
	reg("javax/print/attribute/standard/JobImpressions", "equals", "(Ljava/lang/Object;)Z", "i", 110)
	reg("javax/print/attribute/standard/JobMediaSheets", "equals", "(Ljava/lang/Object;)Z", "i", 110)
	reg("javax/print/attribute/standard/NumberOfDocuments", "equals", "(Ljava/lang/Object;)Z", "i", 110)
	reg("javax/print/attribute/standard/NumberOfInterveningJobs", "equals", "(Ljava/lang/Object;)Z", "i", 110)
	reg("javax/print/attribute/standard/QueuedJobCount", "equals", "(Ljava/lang/Object;)Z", "i", 110)
	reg("javax/print/attribute/standard/JobImpressionsCompleted", "equals", "(Ljava/lang/Object;)Z", "i", 110)
	reg("javax/print/attribute/IntegerSyntax", "hashCode", "()I", "i", 111)
	reg("javax/print/attribute/standard/Copies", "hashCode", "()I", "i", 111)
	reg("javax/print/attribute/standard/JobPriority", "hashCode", "()I", "i", 111)
	reg("javax/print/attribute/standard/JobImpressions", "hashCode", "()I", "i", 111)
	reg("javax/print/attribute/standard/JobMediaSheets", "hashCode", "()I", "i", 111)
	reg("javax/print/attribute/standard/NumberOfDocuments", "hashCode", "()I", "i", 111)
	reg("javax/print/attribute/standard/NumberOfInterveningJobs", "hashCode", "()I", "i", 111)
	reg("javax/print/attribute/standard/QueuedJobCount", "hashCode", "()I", "i", 111)
	reg("javax/print/attribute/standard/JobImpressionsCompleted", "hashCode", "()I", "i", 111)
	reg("javax/print/attribute/IntegerSyntax", "toString", "()Ljava/lang/String;", "l", 112)
	reg("javax/print/attribute/standard/Copies", "toString", "()Ljava/lang/String;", "l", 112)
	reg("javax/print/attribute/standard/JobPriority", "toString", "()Ljava/lang/String;", "l", 112)
	reg("javax/print/attribute/standard/JobImpressions", "toString", "()Ljava/lang/String;", "l", 112)
	reg("javax/print/attribute/standard/JobMediaSheets", "toString", "()Ljava/lang/String;", "l", 112)
	reg("javax/print/attribute/standard/NumberOfDocuments", "toString", "()Ljava/lang/String;", "l", 112)
	reg("javax/print/attribute/standard/NumberOfInterveningJobs", "toString", "()Ljava/lang/String;", "l", 112)
	reg("javax/print/attribute/standard/QueuedJobCount", "toString", "()Ljava/lang/String;", "l", 112)
	reg("javax/print/attribute/standard/JobImpressionsCompleted", "toString", "()Ljava/lang/String;", "l", 112)
	reg("javax/print/attribute/standard/Copies", "getCategory", "()Ljava/lang/Class;", "l", 113)
	reg("javax/print/attribute/standard/JobPriority", "getCategory", "()Ljava/lang/Class;", "l", 113)
	reg("javax/print/attribute/standard/JobImpressions", "getCategory", "()Ljava/lang/Class;", "l", 113)
	reg("javax/print/attribute/standard/JobMediaSheets", "getCategory", "()Ljava/lang/Class;", "l", 113)
	reg("javax/print/attribute/standard/NumberOfDocuments", "getCategory", "()Ljava/lang/Class;", "l", 113)
	reg("javax/print/attribute/standard/NumberOfInterveningJobs", "getCategory", "()Ljava/lang/Class;", "l", 113)
	reg("javax/print/attribute/standard/QueuedJobCount", "getCategory", "()Ljava/lang/Class;", "l", 113)
	reg("javax/print/attribute/standard/JobImpressionsCompleted", "getCategory", "()Ljava/lang/Class;", "l", 113)
	reg("javax/print/attribute/standard/Copies", "getName", "()Ljava/lang/String;", "l", 114)
	reg("javax/print/attribute/standard/JobPriority", "getName", "()Ljava/lang/String;", "l", 114)
	reg("javax/print/attribute/standard/JobImpressions", "getName", "()Ljava/lang/String;", "l", 114)
	reg("javax/print/attribute/standard/JobMediaSheets", "getName", "()Ljava/lang/String;", "l", 114)
	reg("javax/print/attribute/standard/NumberOfDocuments", "getName", "()Ljava/lang/String;", "l", 114)
	reg("javax/print/attribute/standard/NumberOfInterveningJobs", "getName", "()Ljava/lang/String;", "l", 114)
	reg("javax/print/attribute/standard/QueuedJobCount", "getName", "()Ljava/lang/String;", "l", 114)
	reg("javax/print/attribute/standard/JobImpressionsCompleted", "getName", "()Ljava/lang/String;", "l", 114)
	reg("javax/print/attribute/TextSyntax", "<init>", "(Ljava/lang/String;Ljava/util/Locale;)V", "v", 115)
	reg("javax/print/attribute/standard/JobName", "<init>", "(Ljava/lang/String;Ljava/util/Locale;)V", "v", 115)
	reg("javax/print/attribute/standard/DocumentName", "<init>", "(Ljava/lang/String;Ljava/util/Locale;)V", "v", 115)
	reg("javax/print/attribute/standard/RequestingUserName", "<init>", "(Ljava/lang/String;Ljava/util/Locale;)V", "v", 115)
	reg("javax/print/attribute/standard/PrinterName", "<init>", "(Ljava/lang/String;Ljava/util/Locale;)V", "v", 115)
	reg("javax/print/attribute/standard/PrinterInfo", "<init>", "(Ljava/lang/String;Ljava/util/Locale;)V", "v", 115)
	reg("javax/print/attribute/standard/PrinterLocation", "<init>", "(Ljava/lang/String;Ljava/util/Locale;)V", "v", 115)
	reg("javax/print/attribute/standard/JobOriginatingUserName", "<init>", "(Ljava/lang/String;Ljava/util/Locale;)V", "v", 115)
	reg("javax/print/attribute/standard/OutputDeviceAssigned", "<init>", "(Ljava/lang/String;Ljava/util/Locale;)V", "v", 115)
	reg("javax/print/attribute/TextSyntax", "getValue", "()Ljava/lang/String;", "l", 116)
	reg("javax/print/attribute/standard/JobName", "getValue", "()Ljava/lang/String;", "l", 116)
	reg("javax/print/attribute/standard/DocumentName", "getValue", "()Ljava/lang/String;", "l", 116)
	reg("javax/print/attribute/standard/RequestingUserName", "getValue", "()Ljava/lang/String;", "l", 116)
	reg("javax/print/attribute/standard/PrinterName", "getValue", "()Ljava/lang/String;", "l", 116)
	reg("javax/print/attribute/standard/PrinterInfo", "getValue", "()Ljava/lang/String;", "l", 116)
	reg("javax/print/attribute/standard/PrinterLocation", "getValue", "()Ljava/lang/String;", "l", 116)
	reg("javax/print/attribute/standard/JobOriginatingUserName", "getValue", "()Ljava/lang/String;", "l", 116)
	reg("javax/print/attribute/standard/OutputDeviceAssigned", "getValue", "()Ljava/lang/String;", "l", 116)
	reg("javax/print/attribute/TextSyntax", "getLocale", "()Ljava/util/Locale;", "l", 117)
	reg("javax/print/attribute/standard/JobName", "getLocale", "()Ljava/util/Locale;", "l", 117)
	reg("javax/print/attribute/standard/DocumentName", "getLocale", "()Ljava/util/Locale;", "l", 117)
	reg("javax/print/attribute/standard/RequestingUserName", "getLocale", "()Ljava/util/Locale;", "l", 117)
	reg("javax/print/attribute/standard/PrinterName", "getLocale", "()Ljava/util/Locale;", "l", 117)
	reg("javax/print/attribute/standard/PrinterInfo", "getLocale", "()Ljava/util/Locale;", "l", 117)
	reg("javax/print/attribute/standard/PrinterLocation", "getLocale", "()Ljava/util/Locale;", "l", 117)
	reg("javax/print/attribute/standard/JobOriginatingUserName", "getLocale", "()Ljava/util/Locale;", "l", 117)
	reg("javax/print/attribute/standard/OutputDeviceAssigned", "getLocale", "()Ljava/util/Locale;", "l", 117)
	reg("javax/print/attribute/TextSyntax", "equals", "(Ljava/lang/Object;)Z", "i", 110)
	reg("javax/print/attribute/standard/JobName", "equals", "(Ljava/lang/Object;)Z", "i", 110)
	reg("javax/print/attribute/standard/DocumentName", "equals", "(Ljava/lang/Object;)Z", "i", 110)
	reg("javax/print/attribute/standard/RequestingUserName", "equals", "(Ljava/lang/Object;)Z", "i", 110)
	reg("javax/print/attribute/standard/PrinterName", "equals", "(Ljava/lang/Object;)Z", "i", 110)
	reg("javax/print/attribute/standard/PrinterInfo", "equals", "(Ljava/lang/Object;)Z", "i", 110)
	reg("javax/print/attribute/standard/PrinterLocation", "equals", "(Ljava/lang/Object;)Z", "i", 110)
	reg("javax/print/attribute/standard/JobOriginatingUserName", "equals", "(Ljava/lang/Object;)Z", "i", 110)
	reg("javax/print/attribute/standard/OutputDeviceAssigned", "equals", "(Ljava/lang/Object;)Z", "i", 110)
	reg("javax/print/attribute/TextSyntax", "hashCode", "()I", "i", 118)
	reg("javax/print/attribute/standard/JobName", "hashCode", "()I", "i", 118)
	reg("javax/print/attribute/standard/DocumentName", "hashCode", "()I", "i", 118)
	reg("javax/print/attribute/standard/RequestingUserName", "hashCode", "()I", "i", 118)
	reg("javax/print/attribute/standard/PrinterName", "hashCode", "()I", "i", 118)
	reg("javax/print/attribute/standard/PrinterInfo", "hashCode", "()I", "i", 118)
	reg("javax/print/attribute/standard/PrinterLocation", "hashCode", "()I", "i", 118)
	reg("javax/print/attribute/standard/JobOriginatingUserName", "hashCode", "()I", "i", 118)
	reg("javax/print/attribute/standard/OutputDeviceAssigned", "hashCode", "()I", "i", 118)
	reg("javax/print/attribute/TextSyntax", "toString", "()Ljava/lang/String;", "l", 119)
	reg("javax/print/attribute/standard/JobName", "toString", "()Ljava/lang/String;", "l", 119)
	reg("javax/print/attribute/standard/DocumentName", "toString", "()Ljava/lang/String;", "l", 119)
	reg("javax/print/attribute/standard/RequestingUserName", "toString", "()Ljava/lang/String;", "l", 119)
	reg("javax/print/attribute/standard/PrinterName", "toString", "()Ljava/lang/String;", "l", 119)
	reg("javax/print/attribute/standard/PrinterInfo", "toString", "()Ljava/lang/String;", "l", 119)
	reg("javax/print/attribute/standard/PrinterLocation", "toString", "()Ljava/lang/String;", "l", 119)
	reg("javax/print/attribute/standard/JobOriginatingUserName", "toString", "()Ljava/lang/String;", "l", 119)
	reg("javax/print/attribute/standard/OutputDeviceAssigned", "toString", "()Ljava/lang/String;", "l", 119)
	reg("javax/print/attribute/standard/JobName", "getCategory", "()Ljava/lang/Class;", "l", 113)
	reg("javax/print/attribute/standard/DocumentName", "getCategory", "()Ljava/lang/Class;", "l", 113)
	reg("javax/print/attribute/standard/RequestingUserName", "getCategory", "()Ljava/lang/Class;", "l", 113)
	reg("javax/print/attribute/standard/PrinterName", "getCategory", "()Ljava/lang/Class;", "l", 113)
	reg("javax/print/attribute/standard/PrinterInfo", "getCategory", "()Ljava/lang/Class;", "l", 113)
	reg("javax/print/attribute/standard/PrinterLocation", "getCategory", "()Ljava/lang/Class;", "l", 113)
	reg("javax/print/attribute/standard/JobOriginatingUserName", "getCategory", "()Ljava/lang/Class;", "l", 113)
	reg("javax/print/attribute/standard/OutputDeviceAssigned", "getCategory", "()Ljava/lang/Class;", "l", 113)
	reg("javax/print/attribute/standard/JobName", "getName", "()Ljava/lang/String;", "l", 114)
	reg("javax/print/attribute/standard/DocumentName", "getName", "()Ljava/lang/String;", "l", 114)
	reg("javax/print/attribute/standard/RequestingUserName", "getName", "()Ljava/lang/String;", "l", 114)
	reg("javax/print/attribute/standard/PrinterName", "getName", "()Ljava/lang/String;", "l", 114)
	reg("javax/print/attribute/standard/PrinterInfo", "getName", "()Ljava/lang/String;", "l", 114)
	reg("javax/print/attribute/standard/PrinterLocation", "getName", "()Ljava/lang/String;", "l", 114)
	reg("javax/print/attribute/standard/JobOriginatingUserName", "getName", "()Ljava/lang/String;", "l", 114)
	reg("javax/print/attribute/standard/OutputDeviceAssigned", "getName", "()Ljava/lang/String;", "l", 114)
	reg("javax/print/attribute/DateTimeSyntax", "<init>", "(Ljava/util/Date;)V", "v", 120)
	reg("javax/print/attribute/standard/DateTimeAtCreation", "<init>", "(Ljava/util/Date;)V", "v", 120)
	reg("javax/print/attribute/standard/DateTimeAtCompleted", "<init>", "(Ljava/util/Date;)V", "v", 120)
	reg("javax/print/attribute/standard/DateTimeAtProcessing", "<init>", "(Ljava/util/Date;)V", "v", 120)
	reg("javax/print/attribute/DateTimeSyntax", "getValue", "()Ljava/util/Date;", "l", 121)
	reg("javax/print/attribute/standard/DateTimeAtCreation", "getValue", "()Ljava/util/Date;", "l", 121)
	reg("javax/print/attribute/standard/DateTimeAtCompleted", "getValue", "()Ljava/util/Date;", "l", 121)
	reg("javax/print/attribute/standard/DateTimeAtProcessing", "getValue", "()Ljava/util/Date;", "l", 121)
	reg("javax/print/attribute/DateTimeSyntax", "equals", "(Ljava/lang/Object;)Z", "i", 110)
	reg("javax/print/attribute/standard/DateTimeAtCreation", "equals", "(Ljava/lang/Object;)Z", "i", 110)
	reg("javax/print/attribute/standard/DateTimeAtCompleted", "equals", "(Ljava/lang/Object;)Z", "i", 110)
	reg("javax/print/attribute/standard/DateTimeAtProcessing", "equals", "(Ljava/lang/Object;)Z", "i", 110)
	reg("javax/print/attribute/DateTimeSyntax", "hashCode", "()I", "i", 122)
	reg("javax/print/attribute/standard/DateTimeAtCreation", "hashCode", "()I", "i", 122)
	reg("javax/print/attribute/standard/DateTimeAtCompleted", "hashCode", "()I", "i", 122)
	reg("javax/print/attribute/standard/DateTimeAtProcessing", "hashCode", "()I", "i", 122)
	reg("javax/print/attribute/DateTimeSyntax", "toString", "()Ljava/lang/String;", "l", 123)
	reg("javax/print/attribute/standard/DateTimeAtCreation", "toString", "()Ljava/lang/String;", "l", 123)
	reg("javax/print/attribute/standard/DateTimeAtCompleted", "toString", "()Ljava/lang/String;", "l", 123)
	reg("javax/print/attribute/standard/DateTimeAtProcessing", "toString", "()Ljava/lang/String;", "l", 123)
	reg("javax/print/attribute/standard/DateTimeAtCreation", "getCategory", "()Ljava/lang/Class;", "l", 113)
	reg("javax/print/attribute/standard/DateTimeAtCompleted", "getCategory", "()Ljava/lang/Class;", "l", 113)
	reg("javax/print/attribute/standard/DateTimeAtProcessing", "getCategory", "()Ljava/lang/Class;", "l", 113)
	reg("javax/print/attribute/standard/DateTimeAtCreation", "getName", "()Ljava/lang/String;", "l", 114)
	reg("javax/print/attribute/standard/DateTimeAtCompleted", "getName", "()Ljava/lang/String;", "l", 114)
	reg("javax/print/attribute/standard/DateTimeAtProcessing", "getName", "()Ljava/lang/String;", "l", 114)
	reg("javax/print/attribute/EnumSyntax", "<init>", "(I)V", "v", 124)
	reg("javax/print/attribute/standard/Media", "<init>", "(I)V", "v", 124)
	reg("javax/print/attribute/standard/MediaSizeName", "<init>", "(I)V", "v", 124)
	reg("javax/print/attribute/standard/MediaTray", "<init>", "(I)V", "v", 124)
	reg("javax/print/attribute/standard/OrientationRequested", "<init>", "(I)V", "v", 124)
	reg("javax/print/attribute/standard/Chromaticity", "<init>", "(I)V", "v", 124)
	reg("javax/print/attribute/standard/PrintQuality", "<init>", "(I)V", "v", 124)
	reg("javax/print/attribute/standard/Sides", "<init>", "(I)V", "v", 124)
	reg("javax/print/attribute/standard/Finishings", "<init>", "(I)V", "v", 124)
	reg("javax/print/attribute/standard/SheetCollate", "<init>", "(I)V", "v", 124)
	reg("javax/print/attribute/standard/PrinterState", "<init>", "(I)V", "v", 124)
	reg("javax/print/attribute/standard/PrinterIsAcceptingJobs", "<init>", "(I)V", "v", 124)
	reg("javax/print/attribute/standard/ColorSupported", "<init>", "(I)V", "v", 124)
	reg("javax/print/attribute/standard/JobState", "<init>", "(I)V", "v", 124)
	reg("javax/print/attribute/standard/PrinterStateReason", "<init>", "(I)V", "v", 124)
	reg("javax/print/attribute/standard/JobStateReason", "<init>", "(I)V", "v", 124)
	reg("javax/print/attribute/EnumSyntax", "getValue", "()I", "i", 125)
	reg("javax/print/attribute/standard/Media", "getValue", "()I", "i", 125)
	reg("javax/print/attribute/standard/MediaSizeName", "getValue", "()I", "i", 125)
	reg("javax/print/attribute/standard/MediaTray", "getValue", "()I", "i", 125)
	reg("javax/print/attribute/standard/OrientationRequested", "getValue", "()I", "i", 125)
	reg("javax/print/attribute/standard/Chromaticity", "getValue", "()I", "i", 125)
	reg("javax/print/attribute/standard/PrintQuality", "getValue", "()I", "i", 125)
	reg("javax/print/attribute/standard/Sides", "getValue", "()I", "i", 125)
	reg("javax/print/attribute/standard/Finishings", "getValue", "()I", "i", 125)
	reg("javax/print/attribute/standard/SheetCollate", "getValue", "()I", "i", 125)
	reg("javax/print/attribute/standard/PrinterState", "getValue", "()I", "i", 125)
	reg("javax/print/attribute/standard/PrinterIsAcceptingJobs", "getValue", "()I", "i", 125)
	reg("javax/print/attribute/standard/ColorSupported", "getValue", "()I", "i", 125)
	reg("javax/print/attribute/standard/JobState", "getValue", "()I", "i", 125)
	reg("javax/print/attribute/standard/PrinterStateReason", "getValue", "()I", "i", 125)
	reg("javax/print/attribute/standard/JobStateReason", "getValue", "()I", "i", 125)
	reg("javax/print/attribute/EnumSyntax", "clone", "()Ljava/lang/Object;", "l", 126)
	reg("javax/print/attribute/standard/Media", "clone", "()Ljava/lang/Object;", "l", 126)
	reg("javax/print/attribute/standard/MediaSizeName", "clone", "()Ljava/lang/Object;", "l", 126)
	reg("javax/print/attribute/standard/MediaTray", "clone", "()Ljava/lang/Object;", "l", 126)
	reg("javax/print/attribute/standard/OrientationRequested", "clone", "()Ljava/lang/Object;", "l", 126)
	reg("javax/print/attribute/standard/Chromaticity", "clone", "()Ljava/lang/Object;", "l", 126)
	reg("javax/print/attribute/standard/PrintQuality", "clone", "()Ljava/lang/Object;", "l", 126)
	reg("javax/print/attribute/standard/Sides", "clone", "()Ljava/lang/Object;", "l", 126)
	reg("javax/print/attribute/standard/Finishings", "clone", "()Ljava/lang/Object;", "l", 126)
	reg("javax/print/attribute/standard/SheetCollate", "clone", "()Ljava/lang/Object;", "l", 126)
	reg("javax/print/attribute/standard/PrinterState", "clone", "()Ljava/lang/Object;", "l", 126)
	reg("javax/print/attribute/standard/PrinterIsAcceptingJobs", "clone", "()Ljava/lang/Object;", "l", 126)
	reg("javax/print/attribute/standard/ColorSupported", "clone", "()Ljava/lang/Object;", "l", 126)
	reg("javax/print/attribute/standard/JobState", "clone", "()Ljava/lang/Object;", "l", 126)
	reg("javax/print/attribute/standard/PrinterStateReason", "clone", "()Ljava/lang/Object;", "l", 126)
	reg("javax/print/attribute/standard/JobStateReason", "clone", "()Ljava/lang/Object;", "l", 126)
	reg("javax/print/attribute/EnumSyntax", "equals", "(Ljava/lang/Object;)Z", "i", 110)
	reg("javax/print/attribute/standard/Media", "equals", "(Ljava/lang/Object;)Z", "i", 110)
	reg("javax/print/attribute/standard/MediaSizeName", "equals", "(Ljava/lang/Object;)Z", "i", 110)
	reg("javax/print/attribute/standard/MediaTray", "equals", "(Ljava/lang/Object;)Z", "i", 110)
	reg("javax/print/attribute/standard/OrientationRequested", "equals", "(Ljava/lang/Object;)Z", "i", 110)
	reg("javax/print/attribute/standard/Chromaticity", "equals", "(Ljava/lang/Object;)Z", "i", 110)
	reg("javax/print/attribute/standard/PrintQuality", "equals", "(Ljava/lang/Object;)Z", "i", 110)
	reg("javax/print/attribute/standard/Sides", "equals", "(Ljava/lang/Object;)Z", "i", 110)
	reg("javax/print/attribute/standard/Finishings", "equals", "(Ljava/lang/Object;)Z", "i", 110)
	reg("javax/print/attribute/standard/SheetCollate", "equals", "(Ljava/lang/Object;)Z", "i", 110)
	reg("javax/print/attribute/standard/PrinterState", "equals", "(Ljava/lang/Object;)Z", "i", 110)
	reg("javax/print/attribute/standard/PrinterIsAcceptingJobs", "equals", "(Ljava/lang/Object;)Z", "i", 110)
	reg("javax/print/attribute/standard/ColorSupported", "equals", "(Ljava/lang/Object;)Z", "i", 110)
	reg("javax/print/attribute/standard/JobState", "equals", "(Ljava/lang/Object;)Z", "i", 110)
	reg("javax/print/attribute/standard/PrinterStateReason", "equals", "(Ljava/lang/Object;)Z", "i", 110)
	reg("javax/print/attribute/standard/JobStateReason", "equals", "(Ljava/lang/Object;)Z", "i", 110)
	reg("javax/print/attribute/EnumSyntax", "hashCode", "()I", "i", 122)
	reg("javax/print/attribute/standard/Media", "hashCode", "()I", "i", 122)
	reg("javax/print/attribute/standard/MediaSizeName", "hashCode", "()I", "i", 122)
	reg("javax/print/attribute/standard/MediaTray", "hashCode", "()I", "i", 122)
	reg("javax/print/attribute/standard/OrientationRequested", "hashCode", "()I", "i", 122)
	reg("javax/print/attribute/standard/Chromaticity", "hashCode", "()I", "i", 122)
	reg("javax/print/attribute/standard/PrintQuality", "hashCode", "()I", "i", 122)
	reg("javax/print/attribute/standard/Sides", "hashCode", "()I", "i", 122)
	reg("javax/print/attribute/standard/Finishings", "hashCode", "()I", "i", 122)
	reg("javax/print/attribute/standard/SheetCollate", "hashCode", "()I", "i", 122)
	reg("javax/print/attribute/standard/PrinterState", "hashCode", "()I", "i", 122)
	reg("javax/print/attribute/standard/PrinterIsAcceptingJobs", "hashCode", "()I", "i", 122)
	reg("javax/print/attribute/standard/ColorSupported", "hashCode", "()I", "i", 122)
	reg("javax/print/attribute/standard/JobState", "hashCode", "()I", "i", 122)
	reg("javax/print/attribute/standard/PrinterStateReason", "hashCode", "()I", "i", 122)
	reg("javax/print/attribute/standard/JobStateReason", "hashCode", "()I", "i", 122)
	reg("javax/print/attribute/EnumSyntax", "toString", "()Ljava/lang/String;", "l", 127)
	reg("javax/print/attribute/standard/Media", "toString", "()Ljava/lang/String;", "l", 127)
	reg("javax/print/attribute/standard/MediaSizeName", "toString", "()Ljava/lang/String;", "l", 127)
	reg("javax/print/attribute/standard/MediaTray", "toString", "()Ljava/lang/String;", "l", 127)
	reg("javax/print/attribute/standard/OrientationRequested", "toString", "()Ljava/lang/String;", "l", 127)
	reg("javax/print/attribute/standard/Chromaticity", "toString", "()Ljava/lang/String;", "l", 127)
	reg("javax/print/attribute/standard/PrintQuality", "toString", "()Ljava/lang/String;", "l", 127)
	reg("javax/print/attribute/standard/Sides", "toString", "()Ljava/lang/String;", "l", 127)
	reg("javax/print/attribute/standard/Finishings", "toString", "()Ljava/lang/String;", "l", 127)
	reg("javax/print/attribute/standard/SheetCollate", "toString", "()Ljava/lang/String;", "l", 127)
	reg("javax/print/attribute/standard/PrinterState", "toString", "()Ljava/lang/String;", "l", 127)
	reg("javax/print/attribute/standard/PrinterIsAcceptingJobs", "toString", "()Ljava/lang/String;", "l", 127)
	reg("javax/print/attribute/standard/ColorSupported", "toString", "()Ljava/lang/String;", "l", 127)
	reg("javax/print/attribute/standard/JobState", "toString", "()Ljava/lang/String;", "l", 127)
	reg("javax/print/attribute/standard/PrinterStateReason", "toString", "()Ljava/lang/String;", "l", 127)
	reg("javax/print/attribute/standard/JobStateReason", "toString", "()Ljava/lang/String;", "l", 127)
	reg("javax/print/attribute/standard/Media", "getCategory", "()Ljava/lang/Class;", "l", 113)
	reg("javax/print/attribute/standard/MediaSizeName", "getCategory", "()Ljava/lang/Class;", "l", 113)
	reg("javax/print/attribute/standard/MediaTray", "getCategory", "()Ljava/lang/Class;", "l", 113)
	reg("javax/print/attribute/standard/OrientationRequested", "getCategory", "()Ljava/lang/Class;", "l", 113)
	reg("javax/print/attribute/standard/Chromaticity", "getCategory", "()Ljava/lang/Class;", "l", 113)
	reg("javax/print/attribute/standard/PrintQuality", "getCategory", "()Ljava/lang/Class;", "l", 113)
	reg("javax/print/attribute/standard/Sides", "getCategory", "()Ljava/lang/Class;", "l", 113)
	reg("javax/print/attribute/standard/Finishings", "getCategory", "()Ljava/lang/Class;", "l", 113)
	reg("javax/print/attribute/standard/SheetCollate", "getCategory", "()Ljava/lang/Class;", "l", 113)
	reg("javax/print/attribute/standard/PrinterState", "getCategory", "()Ljava/lang/Class;", "l", 113)
	reg("javax/print/attribute/standard/PrinterIsAcceptingJobs", "getCategory", "()Ljava/lang/Class;", "l", 113)
	reg("javax/print/attribute/standard/ColorSupported", "getCategory", "()Ljava/lang/Class;", "l", 113)
	reg("javax/print/attribute/standard/JobState", "getCategory", "()Ljava/lang/Class;", "l", 113)
	reg("javax/print/attribute/standard/PrinterStateReason", "getCategory", "()Ljava/lang/Class;", "l", 113)
	reg("javax/print/attribute/standard/JobStateReason", "getCategory", "()Ljava/lang/Class;", "l", 113)
	reg("javax/print/attribute/standard/Media", "getName", "()Ljava/lang/String;", "l", 114)
	reg("javax/print/attribute/standard/MediaSizeName", "getName", "()Ljava/lang/String;", "l", 114)
	reg("javax/print/attribute/standard/MediaTray", "getName", "()Ljava/lang/String;", "l", 114)
	reg("javax/print/attribute/standard/OrientationRequested", "getName", "()Ljava/lang/String;", "l", 114)
	reg("javax/print/attribute/standard/Chromaticity", "getName", "()Ljava/lang/String;", "l", 114)
	reg("javax/print/attribute/standard/PrintQuality", "getName", "()Ljava/lang/String;", "l", 114)
	reg("javax/print/attribute/standard/Sides", "getName", "()Ljava/lang/String;", "l", 114)
	reg("javax/print/attribute/standard/Finishings", "getName", "()Ljava/lang/String;", "l", 114)
	reg("javax/print/attribute/standard/SheetCollate", "getName", "()Ljava/lang/String;", "l", 114)
	reg("javax/print/attribute/standard/PrinterState", "getName", "()Ljava/lang/String;", "l", 114)
	reg("javax/print/attribute/standard/PrinterIsAcceptingJobs", "getName", "()Ljava/lang/String;", "l", 114)
	reg("javax/print/attribute/standard/ColorSupported", "getName", "()Ljava/lang/String;", "l", 114)
	reg("javax/print/attribute/standard/JobState", "getName", "()Ljava/lang/String;", "l", 114)
	reg("javax/print/attribute/standard/PrinterStateReason", "getName", "()Ljava/lang/String;", "l", 114)
	reg("javax/print/attribute/standard/JobStateReason", "getName", "()Ljava/lang/String;", "l", 114)
	reg("javax/print/attribute/Size2DSyntax", "<init>", "(FFI)V", "v", 128)
	reg("javax/print/attribute/standard/MediaSize", "<init>", "(FFI)V", "v", 128)
	reg("javax/print/attribute/Size2DSyntax", "<init>", "(III)V", "v", 129)
	reg("javax/print/attribute/standard/MediaSize", "<init>", "(III)V", "v", 129)
	reg("javax/print/attribute/Size2DSyntax", "getSize", "(I)[F", "l", 130)
	reg("javax/print/attribute/standard/MediaSize", "getSize", "(I)[F", "l", 130)
	reg("javax/print/attribute/Size2DSyntax", "getX", "(I)F", "l", 131)
	reg("javax/print/attribute/standard/MediaSize", "getX", "(I)F", "l", 131)
	reg("javax/print/attribute/Size2DSyntax", "getY", "(I)F", "l", 132)
	reg("javax/print/attribute/standard/MediaSize", "getY", "(I)F", "l", 132)
	reg("javax/print/attribute/Size2DSyntax", "toString", "(ILjava/lang/String;)Ljava/lang/String;", "l", 133)
	reg("javax/print/attribute/standard/MediaSize", "toString", "(ILjava/lang/String;)Ljava/lang/String;", "l", 133)
	reg("javax/print/attribute/Size2DSyntax", "equals", "(Ljava/lang/Object;)Z", "i", 110)
	reg("javax/print/attribute/standard/MediaSize", "equals", "(Ljava/lang/Object;)Z", "i", 110)
	reg("javax/print/attribute/Size2DSyntax", "hashCode", "()I", "i", 122)
	reg("javax/print/attribute/standard/MediaSize", "hashCode", "()I", "i", 122)
	reg("javax/print/attribute/Size2DSyntax", "toString", "()Ljava/lang/String;", "l", 134)
	reg("javax/print/attribute/standard/MediaSize", "toString", "()Ljava/lang/String;", "l", 134)
	reg("javax/print/attribute/Size2DSyntax", "getXMicrometers", "()I", "i", 135)
	reg("javax/print/attribute/standard/MediaSize", "getXMicrometers", "()I", "i", 135)
	reg("javax/print/attribute/Size2DSyntax", "getYMicrometers", "()I", "i", 136)
	reg("javax/print/attribute/standard/MediaSize", "getYMicrometers", "()I", "i", 136)
	reg("javax/print/attribute/standard/MediaSize", "<init>", "(FFILjavax/print/attribute/standard/MediaSizeName;)V", "v", 137)
	reg("javax/print/attribute/standard/MediaSize", "<init>", "(IIILjavax/print/attribute/standard/MediaSizeName;)V", "v", 138)
	reg("javax/print/attribute/standard/MediaSize", "getMediaSizeName", "()Ljavax/print/attribute/standard/MediaSizeName;", "l", 139)
	reg("javax/print/attribute/standard/MediaSize", "getMediaSizeForName", "(Ljavax/print/attribute/standard/MediaSizeName;)Ljavax/print/attribute/standard/MediaSize;", "sl", 140)
	reg("javax/print/attribute/standard/MediaSize", "findMedia", "(FFI)Ljavax/print/attribute/standard/MediaSizeName;", "sl", 141)
	reg("javax/print/attribute/standard/MediaSize", "getCategory", "()Ljava/lang/Class;", "l", 113)
	reg("javax/print/attribute/standard/MediaSize", "getName", "()Ljava/lang/String;", "l", 114)
	reg("javax/print/attribute/URISyntax", "<init>", "(Ljava/net/URI;)V", "v", 142)
	reg("javax/print/attribute/standard/Destination", "<init>", "(Ljava/net/URI;)V", "v", 142)
	reg("javax/print/attribute/URISyntax", "getURI", "()Ljava/net/URI;", "l", 143)
	reg("javax/print/attribute/standard/Destination", "getURI", "()Ljava/net/URI;", "l", 143)
	reg("javax/print/attribute/URISyntax", "equals", "(Ljava/lang/Object;)Z", "i", 110)
	reg("javax/print/attribute/standard/Destination", "equals", "(Ljava/lang/Object;)Z", "i", 110)
	reg("javax/print/attribute/URISyntax", "hashCode", "()I", "i", 122)
	reg("javax/print/attribute/standard/Destination", "hashCode", "()I", "i", 122)
	reg("javax/print/attribute/URISyntax", "toString", "()Ljava/lang/String;", "l", 123)
	reg("javax/print/attribute/standard/Destination", "toString", "()Ljava/lang/String;", "l", 123)
	reg("javax/print/attribute/standard/Destination", "getCategory", "()Ljava/lang/Class;", "l", 113)
	reg("javax/print/attribute/standard/Destination", "getName", "()Ljava/lang/String;", "l", 114)
	reg("javax/print/event/PrintEvent", "<init>", "(Ljava/lang/Object;)V", "v", 144)
	reg("javax/print/event/PrintEvent", "toString", "()Ljava/lang/String;", "l", 145)
	reg("javax/print/event/PrintJobEvent", "<init>", "(Ljavax/print/DocPrintJob;I)V", "v", 146)
	reg("javax/print/event/PrintJobEvent", "getPrintEventType", "()I", "i", 147)
	reg("javax/print/event/PrintJobEvent", "getPrintJob", "()Ljavax/print/DocPrintJob;", "l", 148)
	reg("javax/print/event/PrintJobAttributeEvent", "<init>", "(Ljavax/print/DocPrintJob;Ljavax/print/attribute/PrintJobAttributeSet;)V", "v", 149)
	reg("javax/print/event/PrintJobAttributeEvent", "getPrintJob", "()Ljavax/print/DocPrintJob;", "l", 150)
	reg("javax/print/event/PrintJobAttributeEvent", "getAttributes", "()Ljavax/print/attribute/PrintJobAttributeSet;", "l", 151)
	reg("javax/print/event/PrintServiceAttributeEvent", "<init>", "(Ljavax/print/PrintService;Ljavax/print/attribute/PrintServiceAttributeSet;)V", "v", 152)
	reg("javax/print/event/PrintServiceAttributeEvent", "getPrintService", "()Ljavax/print/PrintService;", "l", 153)
	reg("javax/print/event/PrintServiceAttributeEvent", "getAttributes", "()Ljavax/print/attribute/PrintServiceAttributeSet;", "l", 154)
	reg("javax/print/event/PrintJobListener", "printDataTransferCompleted", "(Ljavax/print/event/PrintJobEvent;)V", "v", 155)
	reg("javax/print/event/PrintJobListener", "printJobCompleted", "(Ljavax/print/event/PrintJobEvent;)V", "v", 156)
	reg("javax/print/event/PrintJobListener", "printJobFailed", "(Ljavax/print/event/PrintJobEvent;)V", "v", 157)
	reg("javax/print/event/PrintJobListener", "printJobCanceled", "(Ljavax/print/event/PrintJobEvent;)V", "v", 158)
	reg("javax/print/event/PrintJobListener", "printJobNoMoreEvents", "(Ljavax/print/event/PrintJobEvent;)V", "v", 159)
	reg("javax/print/event/PrintJobListener", "printJobRequiresAttention", "(Ljavax/print/event/PrintJobEvent;)V", "v", 160)
	reg("javax/print/event/PrintJobAttributeListener", "attributeUpdate", "(Ljavax/print/event/PrintJobAttributeEvent;)V", "v", 161)
	reg("javax/print/event/PrintServiceAttributeListener", "attributeUpdate", "(Ljavax/print/event/PrintServiceAttributeEvent;)V", "v", 162)
	reg("javax/sound/sampled/UnsupportedAudioFileException", "<init>", "()V", "v", 163)
	reg("javax/sound/sampled/UnsupportedAudioFileException", "<init>", "(Ljava/lang/String;)V", "v", 164)
	reg("javax/sound/sampled/LineUnavailableException", "<init>", "()V", "v", 165)
	reg("javax/sound/sampled/LineUnavailableException", "<init>", "(Ljava/lang/String;)V", "v", 164)
	reg("javax/sound/midi/InvalidMidiDataException", "<init>", "()V", "v", 166)
	reg("javax/sound/midi/InvalidMidiDataException", "<init>", "(Ljava/lang/String;)V", "v", 164)
	reg("javax/sound/midi/MidiUnavailableException", "<init>", "()V", "v", 167)
	reg("javax/sound/midi/MidiUnavailableException", "<init>", "(Ljava/lang/String;)V", "v", 164)
	reg("javax/sound/sampled/AudioFormat", "<init>", "(Ljavax/sound/sampled/AudioFormat$Encoding;FIIIFZ)V", "v", 168)
	reg("javax/sound/sampled/AudioFormat", "<init>", "(Ljavax/sound/sampled/AudioFormat$Encoding;FIIIFZLjava/util/Map;)V", "v", 169)
	reg("javax/sound/sampled/AudioFormat", "<init>", "(FIIZZ)V", "v", 170)
	reg("javax/sound/sampled/AudioFormat", "getEncoding", "()Ljavax/sound/sampled/AudioFormat$Encoding;", "l", 171)
	reg("javax/sound/sampled/AudioFormat", "getSampleRate", "()F", "l", 172)
	reg("javax/sound/sampled/AudioFormat", "getSampleSizeInBits", "()I", "i", 173)
	reg("javax/sound/sampled/AudioFormat", "getChannels", "()I", "i", 174)
	reg("javax/sound/sampled/AudioFormat", "getFrameSize", "()I", "i", 175)
	reg("javax/sound/sampled/AudioFormat", "getFrameRate", "()F", "l", 176)
	reg("javax/sound/sampled/AudioFormat", "isBigEndian", "()Z", "i", 177)
	reg("javax/sound/sampled/AudioFormat", "properties", "()Ljava/util/Map;", "l", 178)
	reg("javax/sound/sampled/AudioFormat", "getProperty", "(Ljava/lang/String;)Ljava/lang/Object;", "l", 179)
	reg("javax/sound/sampled/AudioFormat", "matches", "(Ljavax/sound/sampled/AudioFormat;)Z", "i", 180)
	reg("javax/sound/sampled/AudioFormat", "toString", "()Ljava/lang/String;", "l", 181)
	reg("javax/sound/sampled/AudioFormat$Encoding", "<init>", "(Ljava/lang/String;)V", "v", 182)
	reg("javax/sound/sampled/AudioFormat$Encoding", "equals", "(Ljava/lang/Object;)Z", "i", 183)
	reg("javax/sound/sampled/AudioFormat$Encoding", "hashCode", "()I", "i", 184)
	reg("javax/sound/sampled/AudioFormat$Encoding", "toString", "()Ljava/lang/String;", "l", 185)
	reg("javax/sound/sampled/AudioInputStream", "<init>", "(Ljava/io/InputStream;Ljavax/sound/sampled/AudioFormat;J)V", "v", 186)
	reg("javax/sound/sampled/AudioInputStream", "<init>", "(Ljavax/sound/sampled/TargetDataLine;)V", "v", 187)
	reg("javax/sound/sampled/AudioInputStream", "getFormat", "()Ljavax/sound/sampled/AudioFormat;", "l", 188)
	reg("javax/sound/sampled/AudioInputStream", "getFrameLength", "()J", "l", 189)
	reg("javax/sound/sampled/AudioInputStream", "read", "()I", "i", 190)
	reg("javax/sound/sampled/AudioInputStream", "read", "([B)I", "i", 191)
	reg("javax/sound/sampled/AudioInputStream", "read", "([BII)I", "i", 192)
	reg("javax/sound/sampled/AudioInputStream", "skip", "(J)J", "l", 193)
	reg("javax/sound/sampled/AudioInputStream", "available", "()I", "i", 194)
	reg("javax/sound/sampled/AudioInputStream", "close", "()V", "v", 195)
	reg("javax/sound/sampled/AudioInputStream", "mark", "(I)V", "v", 196)
	reg("javax/sound/sampled/AudioInputStream", "reset", "()V", "v", 197)
	reg("javax/sound/sampled/AudioInputStream", "markSupported", "()Z", "i", 198)
	reg("javax/sound/sampled/AudioSystem", "getMixerInfo", "()[Ljavax/sound/sampled/Mixer$Info;", "sl", 199)
	reg("javax/sound/sampled/AudioSystem", "getMixer", "(Ljavax/sound/sampled/Mixer$Info;)Ljavax/sound/sampled/Mixer;", "sl", 200)
	reg("javax/sound/sampled/AudioSystem", "getSourceLineInfo", "(Ljavax/sound/sampled/Line$Info;)[Ljavax/sound/sampled/Line$Info;", "sl", 201)
	reg("javax/sound/sampled/AudioSystem", "getTargetLineInfo", "(Ljavax/sound/sampled/Line$Info;)[Ljavax/sound/sampled/Line$Info;", "sl", 202)
	reg("javax/sound/sampled/AudioSystem", "isLineSupported", "(Ljavax/sound/sampled/Line$Info;)Z", "si", 203)
	reg("javax/sound/sampled/AudioSystem", "getLine", "(Ljavax/sound/sampled/Line$Info;)Ljavax/sound/sampled/Line;", "sl", 204)
	reg("javax/sound/sampled/AudioSystem", "getClip", "()Ljavax/sound/sampled/Clip;", "sl", 205)
	reg("javax/sound/sampled/AudioSystem", "getClip", "(Ljavax/sound/sampled/Mixer$Info;)Ljavax/sound/sampled/Clip;", "sl", 206)
	reg("javax/sound/sampled/AudioSystem", "getSourceDataLine", "(Ljavax/sound/sampled/AudioFormat;)Ljavax/sound/sampled/SourceDataLine;", "sl", 207)
	reg("javax/sound/sampled/AudioSystem", "getSourceDataLine", "(Ljavax/sound/sampled/AudioFormat;Ljavax/sound/sampled/Mixer$Info;)Ljavax/sound/sampled/SourceDataLine;", "sl", 208)
	reg("javax/sound/sampled/AudioSystem", "getTargetDataLine", "(Ljavax/sound/sampled/AudioFormat;)Ljavax/sound/sampled/TargetDataLine;", "sl", 209)
	reg("javax/sound/sampled/AudioSystem", "getTargetDataLine", "(Ljavax/sound/sampled/AudioFormat;Ljavax/sound/sampled/Mixer$Info;)Ljavax/sound/sampled/TargetDataLine;", "sl", 210)
	reg("javax/sound/sampled/AudioSystem", "getTargetEncodings", "(Ljavax/sound/sampled/AudioFormat$Encoding;)[Ljavax/sound/sampled/AudioFormat$Encoding;", "sl", 211)
	reg("javax/sound/sampled/AudioSystem", "getTargetEncodings", "(Ljavax/sound/sampled/AudioFormat;)[Ljavax/sound/sampled/AudioFormat$Encoding;", "sl", 212)
	reg("javax/sound/sampled/AudioSystem", "isConversionSupported", "(Ljavax/sound/sampled/AudioFormat$Encoding;Ljavax/sound/sampled/AudioFormat;)Z", "si", 213)
	reg("javax/sound/sampled/AudioSystem", "getAudioInputStream", "(Ljavax/sound/sampled/AudioFormat$Encoding;Ljavax/sound/sampled/AudioInputStream;)Ljavax/sound/sampled/AudioInputStream;", "sl", 214)
	reg("javax/sound/sampled/AudioSystem", "getTargetFormats", "(Ljavax/sound/sampled/AudioFormat$Encoding;Ljavax/sound/sampled/AudioFormat;)[Ljavax/sound/sampled/AudioFormat;", "sl", 215)
	reg("javax/sound/sampled/AudioSystem", "isConversionSupported", "(Ljavax/sound/sampled/AudioFormat;Ljavax/sound/sampled/AudioFormat;)Z", "si", 216)
	reg("javax/sound/sampled/AudioSystem", "getAudioInputStream", "(Ljavax/sound/sampled/AudioFormat;Ljavax/sound/sampled/AudioInputStream;)Ljavax/sound/sampled/AudioInputStream;", "sl", 217)
	reg("javax/sound/sampled/AudioSystem", "getAudioFileFormat", "(Ljava/io/InputStream;)Ljavax/sound/sampled/AudioFileFormat;", "sl", 218)
	reg("javax/sound/sampled/AudioSystem", "getAudioFileFormat", "(Ljava/net/URL;)Ljavax/sound/sampled/AudioFileFormat;", "sl", 219)
	reg("javax/sound/sampled/AudioSystem", "getAudioFileFormat", "(Ljava/io/File;)Ljavax/sound/sampled/AudioFileFormat;", "sl", 220)
	reg("javax/sound/sampled/AudioSystem", "getAudioInputStream", "(Ljava/io/InputStream;)Ljavax/sound/sampled/AudioInputStream;", "sl", 221)
	reg("javax/sound/sampled/AudioSystem", "getAudioInputStream", "(Ljava/net/URL;)Ljavax/sound/sampled/AudioInputStream;", "sl", 222)
	reg("javax/sound/sampled/AudioSystem", "getAudioInputStream", "(Ljava/io/File;)Ljavax/sound/sampled/AudioInputStream;", "sl", 223)
	reg("javax/sound/sampled/AudioSystem", "getAudioFileTypes", "()[Ljavax/sound/sampled/AudioFileFormat$Type;", "sl", 224)
	reg("javax/sound/sampled/AudioSystem", "isFileTypeSupported", "(Ljavax/sound/sampled/AudioFileFormat$Type;)Z", "si", 225)
	reg("javax/sound/sampled/AudioSystem", "getAudioFileTypes", "(Ljavax/sound/sampled/AudioInputStream;)[Ljavax/sound/sampled/AudioFileFormat$Type;", "sl", 226)
	reg("javax/sound/sampled/AudioSystem", "isFileTypeSupported", "(Ljavax/sound/sampled/AudioFileFormat$Type;Ljavax/sound/sampled/AudioInputStream;)Z", "si", 227)
	reg("javax/sound/sampled/AudioSystem", "write", "(Ljavax/sound/sampled/AudioInputStream;Ljavax/sound/sampled/AudioFileFormat$Type;Ljava/io/OutputStream;)I", "si", 228)
	reg("javax/sound/sampled/AudioSystem", "write", "(Ljavax/sound/sampled/AudioInputStream;Ljavax/sound/sampled/AudioFileFormat$Type;Ljava/io/File;)I", "si", 229)
	reg("javax/sound/sampled/AudioFileFormat", "<init>", "(Ljavax/sound/sampled/AudioFileFormat$Type;Ljavax/sound/sampled/AudioFormat;I)V", "v", 230)
	reg("javax/sound/sampled/AudioFileFormat", "<init>", "(Ljavax/sound/sampled/AudioFileFormat$Type;Ljavax/sound/sampled/AudioFormat;ILjava/util/Map;)V", "v", 231)
	reg("javax/sound/sampled/AudioFileFormat", "getType", "()Ljavax/sound/sampled/AudioFileFormat$Type;", "l", 232)
	reg("javax/sound/sampled/AudioFileFormat", "getByteLength", "()I", "i", 233)
	reg("javax/sound/sampled/AudioFileFormat", "getFormat", "()Ljavax/sound/sampled/AudioFormat;", "l", 234)
	reg("javax/sound/sampled/AudioFileFormat", "getFrameLength", "()I", "i", 235)
	reg("javax/sound/sampled/AudioFileFormat", "properties", "()Ljava/util/Map;", "l", 236)
	reg("javax/sound/sampled/AudioFileFormat", "getProperty", "(Ljava/lang/String;)Ljava/lang/Object;", "l", 237)
	reg("javax/sound/sampled/AudioFileFormat", "toString", "()Ljava/lang/String;", "l", 238)
	reg("javax/sound/sampled/AudioFileFormat$Type", "<init>", "(Ljava/lang/String;Ljava/lang/String;)V", "v", 239)
	reg("javax/sound/sampled/AudioFileFormat$Type", "equals", "(Ljava/lang/Object;)Z", "i", 240)
	reg("javax/sound/sampled/AudioFileFormat$Type", "hashCode", "()I", "i", 241)
	reg("javax/sound/sampled/AudioFileFormat$Type", "toString", "()Ljava/lang/String;", "l", 242)
	reg("javax/sound/sampled/AudioFileFormat$Type", "getExtension", "()Ljava/lang/String;", "l", 243)
	reg("javax/sound/sampled/Line", "getLineInfo", "()Ljavax/sound/sampled/Line$Info;", "l", 244)
	reg("javax/sound/sampled/DataLine", "getLineInfo", "()Ljavax/sound/sampled/Line$Info;", "l", 244)
	reg("javax/sound/sampled/SourceDataLine", "getLineInfo", "()Ljavax/sound/sampled/Line$Info;", "l", 244)
	reg("javax/sound/sampled/TargetDataLine", "getLineInfo", "()Ljavax/sound/sampled/Line$Info;", "l", 244)
	reg("javax/sound/sampled/Clip", "getLineInfo", "()Ljavax/sound/sampled/Line$Info;", "l", 244)
	reg("javax/sound/sampled/Line", "open", "()V", "v", 245)
	reg("javax/sound/sampled/DataLine", "open", "()V", "v", 245)
	reg("javax/sound/sampled/SourceDataLine", "open", "()V", "v", 245)
	reg("javax/sound/sampled/TargetDataLine", "open", "()V", "v", 245)
	reg("javax/sound/sampled/Clip", "open", "()V", "v", 245)
	reg("javax/sound/sampled/Line", "close", "()V", "v", 246)
	reg("javax/sound/sampled/DataLine", "close", "()V", "v", 246)
	reg("javax/sound/sampled/SourceDataLine", "close", "()V", "v", 246)
	reg("javax/sound/sampled/TargetDataLine", "close", "()V", "v", 246)
	reg("javax/sound/sampled/Clip", "close", "()V", "v", 246)
	reg("javax/sound/sampled/Line", "isOpen", "()Z", "i", 247)
	reg("javax/sound/sampled/DataLine", "isOpen", "()Z", "i", 247)
	reg("javax/sound/sampled/SourceDataLine", "isOpen", "()Z", "i", 247)
	reg("javax/sound/sampled/TargetDataLine", "isOpen", "()Z", "i", 247)
	reg("javax/sound/sampled/Clip", "isOpen", "()Z", "i", 247)
	reg("javax/sound/sampled/Line", "getControls", "()[Ljavax/sound/sampled/Control;", "l", 248)
	reg("javax/sound/sampled/DataLine", "getControls", "()[Ljavax/sound/sampled/Control;", "l", 248)
	reg("javax/sound/sampled/SourceDataLine", "getControls", "()[Ljavax/sound/sampled/Control;", "l", 248)
	reg("javax/sound/sampled/TargetDataLine", "getControls", "()[Ljavax/sound/sampled/Control;", "l", 248)
	reg("javax/sound/sampled/Clip", "getControls", "()[Ljavax/sound/sampled/Control;", "l", 248)
	reg("javax/sound/sampled/Line", "isControlSupported", "(Ljavax/sound/sampled/Control$Type;)Z", "i", 249)
	reg("javax/sound/sampled/DataLine", "isControlSupported", "(Ljavax/sound/sampled/Control$Type;)Z", "i", 249)
	reg("javax/sound/sampled/SourceDataLine", "isControlSupported", "(Ljavax/sound/sampled/Control$Type;)Z", "i", 249)
	reg("javax/sound/sampled/TargetDataLine", "isControlSupported", "(Ljavax/sound/sampled/Control$Type;)Z", "i", 249)
	reg("javax/sound/sampled/Clip", "isControlSupported", "(Ljavax/sound/sampled/Control$Type;)Z", "i", 249)
	reg("javax/sound/sampled/Line", "getControl", "(Ljavax/sound/sampled/Control$Type;)Ljavax/sound/sampled/Control;", "l", 250)
	reg("javax/sound/sampled/DataLine", "getControl", "(Ljavax/sound/sampled/Control$Type;)Ljavax/sound/sampled/Control;", "l", 250)
	reg("javax/sound/sampled/SourceDataLine", "getControl", "(Ljavax/sound/sampled/Control$Type;)Ljavax/sound/sampled/Control;", "l", 250)
	reg("javax/sound/sampled/TargetDataLine", "getControl", "(Ljavax/sound/sampled/Control$Type;)Ljavax/sound/sampled/Control;", "l", 250)
	reg("javax/sound/sampled/Clip", "getControl", "(Ljavax/sound/sampled/Control$Type;)Ljavax/sound/sampled/Control;", "l", 250)
	reg("javax/sound/sampled/Line", "addLineListener", "(Ljavax/sound/sampled/LineListener;)V", "v", 251)
	reg("javax/sound/sampled/DataLine", "addLineListener", "(Ljavax/sound/sampled/LineListener;)V", "v", 251)
	reg("javax/sound/sampled/SourceDataLine", "addLineListener", "(Ljavax/sound/sampled/LineListener;)V", "v", 251)
	reg("javax/sound/sampled/TargetDataLine", "addLineListener", "(Ljavax/sound/sampled/LineListener;)V", "v", 251)
	reg("javax/sound/sampled/Clip", "addLineListener", "(Ljavax/sound/sampled/LineListener;)V", "v", 251)
	reg("javax/sound/sampled/Line", "removeLineListener", "(Ljavax/sound/sampled/LineListener;)V", "v", 252)
	reg("javax/sound/sampled/DataLine", "removeLineListener", "(Ljavax/sound/sampled/LineListener;)V", "v", 252)
	reg("javax/sound/sampled/SourceDataLine", "removeLineListener", "(Ljavax/sound/sampled/LineListener;)V", "v", 252)
	reg("javax/sound/sampled/TargetDataLine", "removeLineListener", "(Ljavax/sound/sampled/LineListener;)V", "v", 252)
	reg("javax/sound/sampled/Clip", "removeLineListener", "(Ljavax/sound/sampled/LineListener;)V", "v", 252)
	reg("javax/sound/sampled/DataLine", "drain", "()V", "v", 253)
	reg("javax/sound/sampled/SourceDataLine", "drain", "()V", "v", 253)
	reg("javax/sound/sampled/TargetDataLine", "drain", "()V", "v", 253)
	reg("javax/sound/sampled/Clip", "drain", "()V", "v", 253)
	reg("javax/sound/sampled/DataLine", "flush", "()V", "v", 254)
	reg("javax/sound/sampled/SourceDataLine", "flush", "()V", "v", 254)
	reg("javax/sound/sampled/TargetDataLine", "flush", "()V", "v", 254)
	reg("javax/sound/sampled/Clip", "flush", "()V", "v", 254)
	reg("javax/sound/sampled/DataLine", "start", "()V", "v", 255)
	reg("javax/sound/sampled/SourceDataLine", "start", "()V", "v", 255)
	reg("javax/sound/sampled/TargetDataLine", "start", "()V", "v", 255)
	reg("javax/sound/sampled/Clip", "start", "()V", "v", 255)
	reg("javax/sound/sampled/DataLine", "stop", "()V", "v", 256)
	reg("javax/sound/sampled/SourceDataLine", "stop", "()V", "v", 256)
	reg("javax/sound/sampled/TargetDataLine", "stop", "()V", "v", 256)
	reg("javax/sound/sampled/Clip", "stop", "()V", "v", 256)
	reg("javax/sound/sampled/DataLine", "isRunning", "()Z", "i", 257)
	reg("javax/sound/sampled/SourceDataLine", "isRunning", "()Z", "i", 257)
	reg("javax/sound/sampled/TargetDataLine", "isRunning", "()Z", "i", 257)
	reg("javax/sound/sampled/Clip", "isRunning", "()Z", "i", 257)
	reg("javax/sound/sampled/DataLine", "isActive", "()Z", "i", 258)
	reg("javax/sound/sampled/SourceDataLine", "isActive", "()Z", "i", 258)
	reg("javax/sound/sampled/TargetDataLine", "isActive", "()Z", "i", 258)
	reg("javax/sound/sampled/Clip", "isActive", "()Z", "i", 258)
	reg("javax/sound/sampled/DataLine", "getFormat", "()Ljavax/sound/sampled/AudioFormat;", "l", 259)
	reg("javax/sound/sampled/SourceDataLine", "getFormat", "()Ljavax/sound/sampled/AudioFormat;", "l", 259)
	reg("javax/sound/sampled/TargetDataLine", "getFormat", "()Ljavax/sound/sampled/AudioFormat;", "l", 259)
	reg("javax/sound/sampled/Clip", "getFormat", "()Ljavax/sound/sampled/AudioFormat;", "l", 259)
	reg("javax/sound/sampled/DataLine", "getBufferSize", "()I", "i", 260)
	reg("javax/sound/sampled/SourceDataLine", "getBufferSize", "()I", "i", 260)
	reg("javax/sound/sampled/TargetDataLine", "getBufferSize", "()I", "i", 260)
	reg("javax/sound/sampled/Clip", "getBufferSize", "()I", "i", 260)
	reg("javax/sound/sampled/DataLine", "available", "()I", "i", 261)
	reg("javax/sound/sampled/SourceDataLine", "available", "()I", "i", 261)
	reg("javax/sound/sampled/TargetDataLine", "available", "()I", "i", 261)
	reg("javax/sound/sampled/Clip", "available", "()I", "i", 261)
	reg("javax/sound/sampled/DataLine", "getFramePosition", "()I", "i", 262)
	reg("javax/sound/sampled/SourceDataLine", "getFramePosition", "()I", "i", 262)
	reg("javax/sound/sampled/TargetDataLine", "getFramePosition", "()I", "i", 262)
	reg("javax/sound/sampled/Clip", "getFramePosition", "()I", "i", 262)
	reg("javax/sound/sampled/DataLine", "getLongFramePosition", "()J", "l", 263)
	reg("javax/sound/sampled/SourceDataLine", "getLongFramePosition", "()J", "l", 263)
	reg("javax/sound/sampled/TargetDataLine", "getLongFramePosition", "()J", "l", 263)
	reg("javax/sound/sampled/Clip", "getLongFramePosition", "()J", "l", 263)
	reg("javax/sound/sampled/DataLine", "getMicrosecondPosition", "()J", "l", 264)
	reg("javax/sound/sampled/SourceDataLine", "getMicrosecondPosition", "()J", "l", 264)
	reg("javax/sound/sampled/TargetDataLine", "getMicrosecondPosition", "()J", "l", 264)
	reg("javax/sound/sampled/Clip", "getMicrosecondPosition", "()J", "l", 264)
	reg("javax/sound/sampled/DataLine", "getLevel", "()F", "l", 265)
	reg("javax/sound/sampled/SourceDataLine", "getLevel", "()F", "l", 265)
	reg("javax/sound/sampled/TargetDataLine", "getLevel", "()F", "l", 265)
	reg("javax/sound/sampled/Clip", "getLevel", "()F", "l", 265)
	reg("javax/sound/sampled/SourceDataLine", "open", "(Ljavax/sound/sampled/AudioFormat;I)V", "v", 266)
	reg("javax/sound/sampled/SourceDataLine", "open", "(Ljavax/sound/sampled/AudioFormat;)V", "v", 266)
	reg("javax/sound/sampled/SourceDataLine", "write", "([BII)I", "i", 267)
	reg("javax/sound/sampled/TargetDataLine", "open", "(Ljavax/sound/sampled/AudioFormat;I)V", "v", 268)
	reg("javax/sound/sampled/TargetDataLine", "open", "(Ljavax/sound/sampled/AudioFormat;)V", "v", 268)
	reg("javax/sound/sampled/TargetDataLine", "read", "([BII)I", "i", 269)
	reg("javax/sound/sampled/Clip", "open", "(Ljavax/sound/sampled/AudioFormat;[BII)V", "v", 270)
	reg("javax/sound/sampled/Clip", "open", "(Ljavax/sound/sampled/AudioInputStream;)V", "v", 270)
	reg("javax/sound/sampled/Clip", "getFrameLength", "()I", "i", 271)
	reg("javax/sound/sampled/Clip", "getMicrosecondLength", "()J", "l", 272)
	reg("javax/sound/sampled/Clip", "setFramePosition", "(I)V", "v", 273)
	reg("javax/sound/sampled/Clip", "setMicrosecondPosition", "(J)V", "v", 274)
	reg("javax/sound/sampled/Clip", "setLoopPoints", "(II)V", "v", 275)
	reg("javax/sound/sampled/Clip", "loop", "(I)V", "v", 276)
	reg("javax/sound/sampled/Mixer", "getMixerInfo", "()Ljavax/sound/sampled/Mixer$Info;", "l", 277)
	reg("javax/sound/sampled/Mixer", "getSourceLineInfo", "()[Ljavax/sound/sampled/Line$Info;", "l", 278)
	reg("javax/sound/sampled/Mixer", "getTargetLineInfo", "()[Ljavax/sound/sampled/Line$Info;", "l", 279)
	reg("javax/sound/sampled/Mixer", "getSourceLineInfo", "(Ljavax/sound/sampled/Line$Info;)[Ljavax/sound/sampled/Line$Info;", "l", 278)
	reg("javax/sound/sampled/Mixer", "getTargetLineInfo", "(Ljavax/sound/sampled/Line$Info;)[Ljavax/sound/sampled/Line$Info;", "l", 279)
	reg("javax/sound/sampled/Mixer", "isLineSupported", "(Ljavax/sound/sampled/Line$Info;)Z", "i", 280)
	reg("javax/sound/sampled/Mixer", "getLine", "(Ljavax/sound/sampled/Line$Info;)Ljavax/sound/sampled/Line;", "l", 281)
	reg("javax/sound/sampled/Mixer", "getMaxLines", "(Ljavax/sound/sampled/Line$Info;)I", "i", 282)
	reg("javax/sound/sampled/Mixer", "getSourceLines", "()[Ljavax/sound/sampled/Line;", "l", 283)
	reg("javax/sound/sampled/Mixer", "getTargetLines", "()[Ljavax/sound/sampled/Line;", "l", 284)
	reg("javax/sound/sampled/Mixer", "synchronize", "([Ljavax/sound/sampled/Line;Z)V", "v", 285)
	reg("javax/sound/sampled/Mixer", "unsynchronize", "([Ljavax/sound/sampled/Line;)V", "v", 286)
	reg("javax/sound/sampled/Mixer", "isSynchronizationSupported", "([Ljavax/sound/sampled/Line;Z)Z", "i", 287)
	reg("javax/sound/sampled/Mixer", "getLineInfo", "()Ljavax/sound/sampled/Line$Info;", "l", 288)
	reg("javax/sound/sampled/Mixer", "open", "()V", "v", 289)
	reg("javax/sound/sampled/Mixer", "close", "()V", "v", 290)
	reg("javax/sound/sampled/Mixer", "isOpen", "()Z", "i", 291)
	reg("javax/sound/sampled/Mixer", "getControls", "()[Ljavax/sound/sampled/Control;", "l", 292)
	reg("javax/sound/sampled/Mixer", "isControlSupported", "(Ljavax/sound/sampled/Control$Type;)Z", "i", 293)
	reg("javax/sound/sampled/Mixer", "getControl", "(Ljavax/sound/sampled/Control$Type;)Ljavax/sound/sampled/Control;", "l", 294)
	reg("javax/sound/sampled/Mixer", "addLineListener", "(Ljavax/sound/sampled/LineListener;)V", "v", 295)
	reg("javax/sound/sampled/Mixer", "removeLineListener", "(Ljavax/sound/sampled/LineListener;)V", "v", 296)
	reg("javax/sound/sampled/Line$Info", "<init>", "(Ljava/lang/Class;)V", "v", 297)
	reg("javax/sound/sampled/Line$Info", "getLineClass", "()Ljava/lang/Class;", "l", 298)
	reg("javax/sound/sampled/Line$Info", "matches", "(Ljavax/sound/sampled/Line$Info;)Z", "i", 299)
	reg("javax/sound/sampled/Line$Info", "toString", "()Ljava/lang/String;", "l", 300)
	reg("javax/sound/sampled/DataLine$Info", "<init>", "(Ljava/lang/Class;[Ljavax/sound/sampled/AudioFormat;II)V", "v", 301)
	reg("javax/sound/sampled/DataLine$Info", "<init>", "(Ljava/lang/Class;Ljavax/sound/sampled/AudioFormat;I)V", "v", 302)
	reg("javax/sound/sampled/DataLine$Info", "<init>", "(Ljava/lang/Class;Ljavax/sound/sampled/AudioFormat;)V", "v", 303)
	reg("javax/sound/sampled/DataLine$Info", "getFormats", "()[Ljavax/sound/sampled/AudioFormat;", "l", 304)
	reg("javax/sound/sampled/DataLine$Info", "isFormatSupported", "(Ljavax/sound/sampled/AudioFormat;)Z", "i", 305)
	reg("javax/sound/sampled/DataLine$Info", "getMinBufferSize", "()I", "i", 306)
	reg("javax/sound/sampled/DataLine$Info", "getMaxBufferSize", "()I", "i", 307)
	reg("javax/sound/sampled/DataLine$Info", "matches", "(Ljavax/sound/sampled/Line$Info;)Z", "i", 308)
	reg("javax/sound/sampled/DataLine$Info", "toString", "()Ljava/lang/String;", "l", 309)
	reg("javax/sound/sampled/Mixer$Info", "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V", "v", 310)
	reg("javax/sound/sampled/Mixer$Info", "getName", "()Ljava/lang/String;", "l", 311)
	reg("javax/sound/sampled/Mixer$Info", "getVendor", "()Ljava/lang/String;", "l", 312)
	reg("javax/sound/sampled/Mixer$Info", "getDescription", "()Ljava/lang/String;", "l", 313)
	reg("javax/sound/sampled/Mixer$Info", "getVersion", "()Ljava/lang/String;", "l", 314)
	reg("javax/sound/sampled/Mixer$Info", "equals", "(Ljava/lang/Object;)Z", "i", 315)
	reg("javax/sound/sampled/Mixer$Info", "hashCode", "()I", "i", 316)
	reg("javax/sound/sampled/Mixer$Info", "toString", "()Ljava/lang/String;", "l", 317)
	reg("javax/sound/sampled/LineEvent", "<init>", "(Ljavax/sound/sampled/Line;Ljavax/sound/sampled/LineEvent$Type;J)V", "v", 318)
	reg("javax/sound/sampled/LineEvent", "getLine", "()Ljavax/sound/sampled/Line;", "l", 319)
	reg("javax/sound/sampled/LineEvent", "getType", "()Ljavax/sound/sampled/LineEvent$Type;", "l", 320)
	reg("javax/sound/sampled/LineEvent", "getFramePosition", "()J", "l", 321)
	reg("javax/sound/sampled/LineEvent", "toString", "()Ljava/lang/String;", "l", 322)
	reg("javax/sound/sampled/LineEvent$Type", "<init>", "(Ljava/lang/String;)V", "v", 323)
	reg("javax/sound/sampled/LineEvent$Type", "equals", "(Ljava/lang/Object;)Z", "i", 324)
	reg("javax/sound/sampled/LineEvent$Type", "hashCode", "()I", "i", 325)
	reg("javax/sound/sampled/LineEvent$Type", "toString", "()Ljava/lang/String;", "l", 326)
	reg("javax/sound/sampled/LineListener", "update", "(Ljavax/sound/sampled/LineEvent;)V", "v", 327)
	reg("javax/sound/sampled/Control", "<init>", "(Ljavax/sound/sampled/Control$Type;)V", "v", 328)
	reg("javax/sound/sampled/Control", "getType", "()Ljavax/sound/sampled/Control$Type;", "l", 329)
	reg("javax/sound/sampled/Control", "toString", "()Ljava/lang/String;", "l", 330)
	reg("javax/sound/sampled/Control$Type", "<init>", "(Ljava/lang/String;)V", "v", 331)
	reg("javax/sound/sampled/BooleanControl$Type", "<init>", "(Ljava/lang/String;)V", "v", 331)
	reg("javax/sound/sampled/FloatControl$Type", "<init>", "(Ljava/lang/String;)V", "v", 331)
	reg("javax/sound/sampled/EnumControl$Type", "<init>", "(Ljava/lang/String;)V", "v", 331)
	reg("javax/sound/sampled/CompoundControl$Type", "<init>", "(Ljava/lang/String;)V", "v", 331)
	reg("javax/sound/sampled/Control$Type", "<init>", "(Ljava/lang/String;)V", "v", 332)
	reg("javax/sound/sampled/Control$Type", "equals", "(Ljava/lang/Object;)Z", "i", 315)
	reg("javax/sound/sampled/Control$Type", "hashCode", "()I", "i", 316)
	reg("javax/sound/sampled/Control$Type", "toString", "()Ljava/lang/String;", "l", 317)
	reg("javax/sound/sampled/BooleanControl$Type", "<init>", "(Ljava/lang/String;)V", "v", 333)
	reg("javax/sound/sampled/BooleanControl$Type", "equals", "(Ljava/lang/Object;)Z", "i", 315)
	reg("javax/sound/sampled/BooleanControl$Type", "hashCode", "()I", "i", 316)
	reg("javax/sound/sampled/BooleanControl$Type", "toString", "()Ljava/lang/String;", "l", 317)
	reg("javax/sound/sampled/FloatControl$Type", "<init>", "(Ljava/lang/String;)V", "v", 334)
	reg("javax/sound/sampled/FloatControl$Type", "equals", "(Ljava/lang/Object;)Z", "i", 315)
	reg("javax/sound/sampled/FloatControl$Type", "hashCode", "()I", "i", 316)
	reg("javax/sound/sampled/FloatControl$Type", "toString", "()Ljava/lang/String;", "l", 317)
	reg("javax/sound/sampled/EnumControl$Type", "<init>", "(Ljava/lang/String;)V", "v", 335)
	reg("javax/sound/sampled/EnumControl$Type", "equals", "(Ljava/lang/Object;)Z", "i", 315)
	reg("javax/sound/sampled/EnumControl$Type", "hashCode", "()I", "i", 316)
	reg("javax/sound/sampled/EnumControl$Type", "toString", "()Ljava/lang/String;", "l", 317)
	reg("javax/sound/sampled/CompoundControl$Type", "<init>", "(Ljava/lang/String;)V", "v", 336)
	reg("javax/sound/sampled/CompoundControl$Type", "equals", "(Ljava/lang/Object;)Z", "i", 315)
	reg("javax/sound/sampled/CompoundControl$Type", "hashCode", "()I", "i", 316)
	reg("javax/sound/sampled/CompoundControl$Type", "toString", "()Ljava/lang/String;", "l", 317)
	reg("javax/sound/sampled/BooleanControl", "<init>", "(Ljavax/sound/sampled/BooleanControl$Type;ZLjava/lang/String;Ljava/lang/String;)V", "v", 337)
	reg("javax/sound/sampled/BooleanControl", "<init>", "(Ljavax/sound/sampled/BooleanControl$Type;Z)V", "v", 338)
	reg("javax/sound/sampled/BooleanControl", "setValue", "(Z)V", "v", 339)
	reg("javax/sound/sampled/BooleanControl", "getValue", "()Z", "i", 340)
	reg("javax/sound/sampled/BooleanControl", "getStateLabel", "(Z)Ljava/lang/String;", "l", 341)
	reg("javax/sound/sampled/BooleanControl", "toString", "()Ljava/lang/String;", "l", 330)
	reg("javax/sound/sampled/FloatControl", "<init>", "(Ljavax/sound/sampled/FloatControl$Type;FFFIFLjava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V", "v", 342)
	reg("javax/sound/sampled/FloatControl", "<init>", "(Ljavax/sound/sampled/FloatControl$Type;FFFIFLjava/lang/String;)V", "v", 343)
	reg("javax/sound/sampled/FloatControl", "setValue", "(F)V", "v", 344)
	reg("javax/sound/sampled/FloatControl", "getValue", "()F", "l", 345)
	reg("javax/sound/sampled/FloatControl", "getMaximum", "()F", "l", 346)
	reg("javax/sound/sampled/FloatControl", "getMinimum", "()F", "l", 347)
	reg("javax/sound/sampled/FloatControl", "getUnits", "()Ljava/lang/String;", "l", 348)
	reg("javax/sound/sampled/FloatControl", "getMinLabel", "()Ljava/lang/String;", "l", 349)
	reg("javax/sound/sampled/FloatControl", "getMidLabel", "()Ljava/lang/String;", "l", 350)
	reg("javax/sound/sampled/FloatControl", "getMaxLabel", "()Ljava/lang/String;", "l", 351)
	reg("javax/sound/sampled/FloatControl", "getPrecision", "()F", "l", 352)
	reg("javax/sound/sampled/FloatControl", "getUpdatePeriod", "()I", "i", 353)
	reg("javax/sound/sampled/FloatControl", "shift", "(FFI)V", "v", 354)
	reg("javax/sound/sampled/FloatControl", "toString", "()Ljava/lang/String;", "l", 330)
	reg("javax/sound/sampled/EnumControl", "<init>", "(Ljavax/sound/sampled/EnumControl$Type;[Ljava/lang/Object;Ljava/lang/Object;)V", "v", 355)
	reg("javax/sound/sampled/EnumControl", "setValue", "(Ljava/lang/Object;)V", "v", 356)
	reg("javax/sound/sampled/EnumControl", "getValue", "()Ljava/lang/Object;", "l", 357)
	reg("javax/sound/sampled/EnumControl", "getValues", "()[Ljava/lang/Object;", "l", 358)
	reg("javax/sound/sampled/EnumControl", "toString", "()Ljava/lang/String;", "l", 330)
	reg("javax/sound/sampled/CompoundControl", "<init>", "(Ljavax/sound/sampled/CompoundControl$Type;[Ljavax/sound/sampled/Control;)V", "v", 359)
	reg("javax/sound/sampled/CompoundControl", "getMemberControls", "()[Ljavax/sound/sampled/Control;", "l", 360)
	reg("javax/sound/sampled/CompoundControl", "toString", "()Ljava/lang/String;", "l", 330)
	reg("javax/sound/midi/MidiMessage", "<init>", "([B)V", "v", 361)
	reg("javax/sound/midi/MidiMessage", "setMessage", "([BI)V", "v", 362)
	reg("javax/sound/midi/MidiMessage", "getMessage", "()[B", "l", 363)
	reg("javax/sound/midi/MidiMessage", "getStatus", "()I", "i", 364)
	reg("javax/sound/midi/MidiMessage", "getLength", "()I", "i", 365)
	reg("javax/sound/midi/MidiMessage", "clone", "()Ljava/lang/Object;", "l", 366)
	reg("javax/sound/midi/ShortMessage", "<init>", "()V", "v", 367)
	reg("javax/sound/midi/ShortMessage", "<init>", "(I)V", "v", 368)
	reg("javax/sound/midi/ShortMessage", "<init>", "(II)V", "v", 369)
	reg("javax/sound/midi/ShortMessage", "<init>", "(III)V", "v", 370)
	reg("javax/sound/midi/ShortMessage", "<init>", "(IIII)V", "v", 371)
	reg("javax/sound/midi/ShortMessage", "<init>", "([B)V", "v", 372)
	reg("javax/sound/midi/ShortMessage", "setMessage", "(I)V", "v", 373)
	reg("javax/sound/midi/ShortMessage", "setMessage", "(II)V", "v", 374)
	reg("javax/sound/midi/ShortMessage", "setMessage", "(III)V", "v", 375)
	reg("javax/sound/midi/ShortMessage", "setMessage", "(IIII)V", "v", 376)
	reg("javax/sound/midi/ShortMessage", "getChannel", "()I", "i", 377)
	reg("javax/sound/midi/ShortMessage", "getCommand", "()I", "i", 378)
	reg("javax/sound/midi/ShortMessage", "getData1", "()I", "i", 379)
	reg("javax/sound/midi/ShortMessage", "getData2", "()I", "i", 380)
	reg("javax/sound/midi/ShortMessage", "clone", "()Ljava/lang/Object;", "l", 366)
	reg("javax/sound/midi/MetaMessage", "<init>", "()V", "v", 381)
	reg("javax/sound/midi/MetaMessage", "<init>", "(I[BI)V", "v", 382)
	reg("javax/sound/midi/MetaMessage", "<init>", "([B)V", "v", 383)
	reg("javax/sound/midi/MetaMessage", "setMessage", "(I[BI)V", "v", 384)
	reg("javax/sound/midi/MetaMessage", "getType", "()I", "i", 385)
	reg("javax/sound/midi/MetaMessage", "getData", "()[B", "l", 386)
	reg("javax/sound/midi/MetaMessage", "clone", "()Ljava/lang/Object;", "l", 366)
	reg("javax/sound/midi/SysexMessage", "<init>", "()V", "v", 387)
	reg("javax/sound/midi/SysexMessage", "<init>", "([BI)V", "v", 388)
	reg("javax/sound/midi/SysexMessage", "<init>", "(I[BI)V", "v", 389)
	reg("javax/sound/midi/SysexMessage", "<init>", "([B)V", "v", 390)
	reg("javax/sound/midi/SysexMessage", "setMessage", "([BI)V", "v", 391)
	reg("javax/sound/midi/SysexMessage", "setMessage", "(I[BI)V", "v", 392)
	reg("javax/sound/midi/SysexMessage", "getData", "()[B", "l", 393)
	reg("javax/sound/midi/SysexMessage", "clone", "()Ljava/lang/Object;", "l", 366)
	reg("javax/sound/midi/MidiEvent", "<init>", "(Ljavax/sound/midi/MidiMessage;J)V", "v", 394)
	reg("javax/sound/midi/MidiEvent", "getMessage", "()Ljavax/sound/midi/MidiMessage;", "l", 395)
	reg("javax/sound/midi/MidiEvent", "setTick", "(J)V", "v", 396)
	reg("javax/sound/midi/MidiEvent", "getTick", "()J", "l", 397)
	reg("javax/sound/midi/Track", "add", "(Ljavax/sound/midi/MidiEvent;)Z", "i", 398)
	reg("javax/sound/midi/Track", "remove", "(Ljavax/sound/midi/MidiEvent;)Z", "i", 399)
	reg("javax/sound/midi/Track", "get", "(I)Ljavax/sound/midi/MidiEvent;", "l", 400)
	reg("javax/sound/midi/Track", "size", "()I", "i", 401)
	reg("javax/sound/midi/Track", "ticks", "()J", "l", 402)
	reg("javax/sound/midi/Sequence", "<init>", "(FI)V", "v", 403)
	reg("javax/sound/midi/Sequence", "<init>", "(FII)V", "v", 404)
	reg("javax/sound/midi/Sequence", "getDivisionType", "()F", "l", 405)
	reg("javax/sound/midi/Sequence", "getResolution", "()I", "i", 406)
	reg("javax/sound/midi/Sequence", "createTrack", "()Ljavax/sound/midi/Track;", "l", 407)
	reg("javax/sound/midi/Sequence", "deleteTrack", "(Ljavax/sound/midi/Track;)Z", "i", 408)
	reg("javax/sound/midi/Sequence", "getTracks", "()[Ljavax/sound/midi/Track;", "l", 409)
	reg("javax/sound/midi/Sequence", "getMicrosecondLength", "()J", "l", 410)
	reg("javax/sound/midi/Sequence", "getTickLength", "()J", "l", 411)
	reg("javax/sound/midi/Sequence", "getPatchList", "()[Ljavax/sound/midi/Patch;", "l", 412)
	reg("javax/sound/midi/MidiFileFormat", "<init>", "(IFIIJ)V", "v", 413)
	reg("javax/sound/midi/MidiFileFormat", "<init>", "(IFIIJLjava/util/Map;)V", "v", 414)
	reg("javax/sound/midi/MidiFileFormat", "getType", "()I", "i", 415)
	reg("javax/sound/midi/MidiFileFormat", "getDivisionType", "()F", "l", 416)
	reg("javax/sound/midi/MidiFileFormat", "getResolution", "()I", "i", 417)
	reg("javax/sound/midi/MidiFileFormat", "getByteLength", "()I", "i", 418)
	reg("javax/sound/midi/MidiFileFormat", "getMicrosecondLength", "()J", "l", 419)
	reg("javax/sound/midi/MidiFileFormat", "properties", "()Ljava/util/Map;", "l", 420)
	reg("javax/sound/midi/MidiFileFormat", "getProperty", "(Ljava/lang/String;)Ljava/lang/Object;", "l", 421)
	reg("javax/sound/midi/MidiSystem", "getMidiDeviceInfo", "()[Ljavax/sound/midi/MidiDevice$Info;", "sl", 422)
	reg("javax/sound/midi/MidiSystem", "getMidiDevice", "(Ljavax/sound/midi/MidiDevice$Info;)Ljavax/sound/midi/MidiDevice;", "sl", 423)
	reg("javax/sound/midi/MidiSystem", "getReceiver", "()Ljavax/sound/midi/Receiver;", "sl", 424)
	reg("javax/sound/midi/MidiSystem", "getTransmitter", "()Ljavax/sound/midi/Transmitter;", "sl", 425)
	reg("javax/sound/midi/MidiSystem", "getSynthesizer", "()Ljavax/sound/midi/Synthesizer;", "sl", 426)
	reg("javax/sound/midi/MidiSystem", "getSequencer", "()Ljavax/sound/midi/Sequencer;", "sl", 427)
	reg("javax/sound/midi/MidiSystem", "getSequencer", "(Z)Ljavax/sound/midi/Sequencer;", "sl", 428)
	reg("javax/sound/midi/MidiSystem", "getSoundbank", "(Ljava/io/InputStream;)Ljavax/sound/midi/Soundbank;", "sl", 429)
	reg("javax/sound/midi/MidiSystem", "getSoundbank", "(Ljava/net/URL;)Ljavax/sound/midi/Soundbank;", "sl", 430)
	reg("javax/sound/midi/MidiSystem", "getSoundbank", "(Ljava/io/File;)Ljavax/sound/midi/Soundbank;", "sl", 431)
	reg("javax/sound/midi/MidiSystem", "getMidiFileFormat", "(Ljava/io/InputStream;)Ljavax/sound/midi/MidiFileFormat;", "sl", 432)
	reg("javax/sound/midi/MidiSystem", "getMidiFileFormat", "(Ljava/net/URL;)Ljavax/sound/midi/MidiFileFormat;", "sl", 433)
	reg("javax/sound/midi/MidiSystem", "getMidiFileFormat", "(Ljava/io/File;)Ljavax/sound/midi/MidiFileFormat;", "sl", 434)
	reg("javax/sound/midi/MidiSystem", "getSequence", "(Ljava/io/InputStream;)Ljavax/sound/midi/Sequence;", "sl", 435)
	reg("javax/sound/midi/MidiSystem", "getSequence", "(Ljava/net/URL;)Ljavax/sound/midi/Sequence;", "sl", 436)
	reg("javax/sound/midi/MidiSystem", "getSequence", "(Ljava/io/File;)Ljavax/sound/midi/Sequence;", "sl", 437)
	reg("javax/sound/midi/MidiSystem", "getMidiFileTypes", "()[I", "sl", 438)
	reg("javax/sound/midi/MidiSystem", "isFileTypeSupported", "(I)Z", "si", 439)
	reg("javax/sound/midi/MidiSystem", "getMidiFileTypes", "(Ljavax/sound/midi/Sequence;)[I", "sl", 440)
	reg("javax/sound/midi/MidiSystem", "isFileTypeSupported", "(ILjavax/sound/midi/Sequence;)Z", "si", 441)
	reg("javax/sound/midi/MidiSystem", "write", "(Ljavax/sound/midi/Sequence;ILjava/io/OutputStream;)I", "si", 442)
	reg("javax/sound/midi/MidiSystem", "write", "(Ljavax/sound/midi/Sequence;ILjava/io/File;)I", "si", 443)
	reg("javax/sound/midi/MidiDevice$Info", "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V", "v", 444)
	reg("javax/sound/midi/MidiDevice$Info", "getName", "()Ljava/lang/String;", "l", 311)
	reg("javax/sound/midi/MidiDevice$Info", "getVendor", "()Ljava/lang/String;", "l", 312)
	reg("javax/sound/midi/MidiDevice$Info", "getDescription", "()Ljava/lang/String;", "l", 313)
	reg("javax/sound/midi/MidiDevice$Info", "getVersion", "()Ljava/lang/String;", "l", 314)
	reg("javax/sound/midi/MidiDevice$Info", "equals", "(Ljava/lang/Object;)Z", "i", 315)
	reg("javax/sound/midi/MidiDevice$Info", "hashCode", "()I", "i", 316)
	reg("javax/sound/midi/MidiDevice$Info", "toString", "()Ljava/lang/String;", "l", 317)
	reg("javax/sound/midi/MidiDevice", "getDeviceInfo", "()Ljavax/sound/midi/MidiDevice$Info;", "l", 445)
	reg("javax/sound/midi/Sequencer", "getDeviceInfo", "()Ljavax/sound/midi/MidiDevice$Info;", "l", 445)
	reg("javax/sound/midi/Synthesizer", "getDeviceInfo", "()Ljavax/sound/midi/MidiDevice$Info;", "l", 445)
	reg("javax/sound/midi/MidiDevice", "open", "()V", "v", 446)
	reg("javax/sound/midi/Sequencer", "open", "()V", "v", 446)
	reg("javax/sound/midi/Synthesizer", "open", "()V", "v", 446)
	reg("javax/sound/midi/MidiDevice", "close", "()V", "v", 447)
	reg("javax/sound/midi/Sequencer", "close", "()V", "v", 447)
	reg("javax/sound/midi/Synthesizer", "close", "()V", "v", 447)
	reg("javax/sound/midi/MidiDevice", "isOpen", "()Z", "i", 448)
	reg("javax/sound/midi/Sequencer", "isOpen", "()Z", "i", 448)
	reg("javax/sound/midi/Synthesizer", "isOpen", "()Z", "i", 448)
	reg("javax/sound/midi/MidiDevice", "getMicrosecondPosition", "()J", "l", 449)
	reg("javax/sound/midi/Sequencer", "getMicrosecondPosition", "()J", "l", 449)
	reg("javax/sound/midi/Synthesizer", "getMicrosecondPosition", "()J", "l", 449)
	reg("javax/sound/midi/MidiDevice", "getMaxReceivers", "()I", "i", 450)
	reg("javax/sound/midi/Sequencer", "getMaxReceivers", "()I", "i", 450)
	reg("javax/sound/midi/Synthesizer", "getMaxReceivers", "()I", "i", 450)
	reg("javax/sound/midi/MidiDevice", "getMaxTransmitters", "()I", "i", 451)
	reg("javax/sound/midi/Sequencer", "getMaxTransmitters", "()I", "i", 451)
	reg("javax/sound/midi/Synthesizer", "getMaxTransmitters", "()I", "i", 451)
	reg("javax/sound/midi/MidiDevice", "getReceiver", "()Ljavax/sound/midi/Receiver;", "l", 452)
	reg("javax/sound/midi/Sequencer", "getReceiver", "()Ljavax/sound/midi/Receiver;", "l", 452)
	reg("javax/sound/midi/Synthesizer", "getReceiver", "()Ljavax/sound/midi/Receiver;", "l", 452)
	reg("javax/sound/midi/MidiDevice", "getReceivers", "()Ljava/util/List;", "l", 453)
	reg("javax/sound/midi/Sequencer", "getReceivers", "()Ljava/util/List;", "l", 453)
	reg("javax/sound/midi/Synthesizer", "getReceivers", "()Ljava/util/List;", "l", 453)
	reg("javax/sound/midi/MidiDevice", "getTransmitter", "()Ljavax/sound/midi/Transmitter;", "l", 454)
	reg("javax/sound/midi/Sequencer", "getTransmitter", "()Ljavax/sound/midi/Transmitter;", "l", 454)
	reg("javax/sound/midi/Synthesizer", "getTransmitter", "()Ljavax/sound/midi/Transmitter;", "l", 454)
	reg("javax/sound/midi/MidiDevice", "getTransmitters", "()Ljava/util/List;", "l", 455)
	reg("javax/sound/midi/Sequencer", "getTransmitters", "()Ljava/util/List;", "l", 455)
	reg("javax/sound/midi/Synthesizer", "getTransmitters", "()Ljava/util/List;", "l", 455)
	reg("javax/sound/midi/Sequencer", "setSequence", "(Ljavax/sound/midi/Sequence;)V", "v", 456)
	reg("javax/sound/midi/Sequencer", "setSequence", "(Ljava/io/InputStream;)V", "v", 457)
	reg("javax/sound/midi/Sequencer", "getSequence", "()Ljavax/sound/midi/Sequence;", "l", 458)
	reg("javax/sound/midi/Sequencer", "start", "()V", "v", 459)
	reg("javax/sound/midi/Sequencer", "stop", "()V", "v", 460)
	reg("javax/sound/midi/Sequencer", "isRunning", "()Z", "i", 461)
	reg("javax/sound/midi/Sequencer", "startRecording", "()V", "v", 462)
	reg("javax/sound/midi/Sequencer", "stopRecording", "()V", "v", 463)
	reg("javax/sound/midi/Sequencer", "isRecording", "()Z", "i", 464)
	reg("javax/sound/midi/Sequencer", "recordEnable", "(Ljavax/sound/midi/Track;I)V", "v", 465)
	reg("javax/sound/midi/Sequencer", "recordDisable", "(Ljavax/sound/midi/Track;)V", "v", 466)
	reg("javax/sound/midi/Sequencer", "getTempoInBPM", "()F", "l", 467)
	reg("javax/sound/midi/Sequencer", "setTempoInBPM", "(F)V", "v", 468)
	reg("javax/sound/midi/Sequencer", "getTempoInMPQ", "()F", "l", 469)
	reg("javax/sound/midi/Sequencer", "setTempoInMPQ", "(F)V", "v", 470)
	reg("javax/sound/midi/Sequencer", "setTempoFactor", "(F)V", "v", 471)
	reg("javax/sound/midi/Sequencer", "getTempoFactor", "()F", "l", 472)
	reg("javax/sound/midi/Sequencer", "getTickLength", "()J", "l", 473)
	reg("javax/sound/midi/Sequencer", "getTickPosition", "()J", "l", 474)
	reg("javax/sound/midi/Sequencer", "setTickPosition", "(J)V", "v", 475)
	reg("javax/sound/midi/Sequencer", "getMicrosecondLength", "()J", "l", 476)
	reg("javax/sound/midi/Sequencer", "getMicrosecondPosition", "()J", "l", 477)
	reg("javax/sound/midi/Sequencer", "setMicrosecondPosition", "(J)V", "v", 478)
	reg("javax/sound/midi/Sequencer", "setMasterSyncMode", "(Ljavax/sound/midi/Sequencer$SyncMode;)V", "v", 479)
	reg("javax/sound/midi/Sequencer", "getMasterSyncMode", "()Ljavax/sound/midi/Sequencer$SyncMode;", "l", 480)
	reg("javax/sound/midi/Sequencer", "getMasterSyncModes", "()[Ljavax/sound/midi/Sequencer$SyncMode;", "l", 481)
	reg("javax/sound/midi/Sequencer", "setSlaveSyncMode", "(Ljavax/sound/midi/Sequencer$SyncMode;)V", "v", 482)
	reg("javax/sound/midi/Sequencer", "getSlaveSyncMode", "()Ljavax/sound/midi/Sequencer$SyncMode;", "l", 483)
	reg("javax/sound/midi/Sequencer", "getSlaveSyncModes", "()[Ljavax/sound/midi/Sequencer$SyncMode;", "l", 484)
	reg("javax/sound/midi/Sequencer", "setTrackMute", "(IZ)V", "v", 485)
	reg("javax/sound/midi/Sequencer", "getTrackMute", "(I)Z", "i", 486)
	reg("javax/sound/midi/Sequencer", "setTrackSolo", "(IZ)V", "v", 487)
	reg("javax/sound/midi/Sequencer", "getTrackSolo", "(I)Z", "i", 488)
	reg("javax/sound/midi/Sequencer", "addMetaEventListener", "(Ljavax/sound/midi/MetaEventListener;)Z", "i", 489)
	reg("javax/sound/midi/Sequencer", "removeMetaEventListener", "(Ljavax/sound/midi/MetaEventListener;)V", "v", 490)
	reg("javax/sound/midi/Sequencer", "addControllerEventListener", "(Ljavax/sound/midi/ControllerEventListener;[I)[I", "l", 491)
	reg("javax/sound/midi/Sequencer", "removeControllerEventListener", "(Ljavax/sound/midi/ControllerEventListener;[I)[I", "l", 492)
	reg("javax/sound/midi/Sequencer", "setLoopStartPoint", "(J)V", "v", 493)
	reg("javax/sound/midi/Sequencer", "getLoopStartPoint", "()J", "l", 494)
	reg("javax/sound/midi/Sequencer", "setLoopEndPoint", "(J)V", "v", 495)
	reg("javax/sound/midi/Sequencer", "getLoopEndPoint", "()J", "l", 496)
	reg("javax/sound/midi/Sequencer", "setLoopCount", "(I)V", "v", 497)
	reg("javax/sound/midi/Sequencer", "getLoopCount", "()I", "i", 498)
	reg("javax/sound/midi/Synthesizer", "getMaxPolyphony", "()I", "i", 499)
	reg("javax/sound/midi/Synthesizer", "getLatency", "()J", "l", 500)
	reg("javax/sound/midi/Synthesizer", "getChannels", "()[Ljavax/sound/midi/MidiChannel;", "l", 501)
	reg("javax/sound/midi/Synthesizer", "getVoiceStatus", "()[Ljavax/sound/midi/VoiceStatus;", "l", 502)
	reg("javax/sound/midi/Synthesizer", "isSoundbankSupported", "(Ljavax/sound/midi/Soundbank;)Z", "i", 503)
	reg("javax/sound/midi/Synthesizer", "loadInstrument", "(Ljavax/sound/midi/Instrument;)Z", "i", 504)
	reg("javax/sound/midi/Synthesizer", "unloadInstrument", "(Ljavax/sound/midi/Instrument;)V", "v", 505)
	reg("javax/sound/midi/Synthesizer", "remapInstrument", "(Ljavax/sound/midi/Instrument;Ljavax/sound/midi/Instrument;)Z", "i", 506)
	reg("javax/sound/midi/Synthesizer", "getDefaultSoundbank", "()Ljavax/sound/midi/Soundbank;", "l", 507)
	reg("javax/sound/midi/Synthesizer", "getAvailableInstruments", "()[Ljavax/sound/midi/Instrument;", "l", 508)
	reg("javax/sound/midi/Synthesizer", "getLoadedInstruments", "()[Ljavax/sound/midi/Instrument;", "l", 509)
	reg("javax/sound/midi/Synthesizer", "loadAllInstruments", "(Ljavax/sound/midi/Soundbank;)Z", "i", 510)
	reg("javax/sound/midi/Synthesizer", "unloadAllInstruments", "(Ljavax/sound/midi/Soundbank;)V", "v", 511)
	reg("javax/sound/midi/Synthesizer", "loadInstruments", "(Ljavax/sound/midi/Soundbank;[Ljavax/sound/midi/Patch;)Z", "i", 512)
	reg("javax/sound/midi/Synthesizer", "unloadInstruments", "(Ljavax/sound/midi/Soundbank;[Ljavax/sound/midi/Patch;)V", "v", 513)
	reg("javax/sound/midi/Receiver", "send", "(Ljavax/sound/midi/MidiMessage;J)V", "v", 514)
	reg("javax/sound/midi/MidiDeviceReceiver", "send", "(Ljavax/sound/midi/MidiMessage;J)V", "v", 514)
	reg("javax/sound/midi/Receiver", "close", "()V", "v", 515)
	reg("javax/sound/midi/MidiDeviceReceiver", "close", "()V", "v", 515)
	reg("javax/sound/midi/MidiDeviceReceiver", "getMidiDevice", "()Ljavax/sound/midi/MidiDevice;", "l", 516)
	reg("javax/sound/midi/Transmitter", "setReceiver", "(Ljavax/sound/midi/Receiver;)V", "v", 517)
	reg("javax/sound/midi/MidiDeviceTransmitter", "setReceiver", "(Ljavax/sound/midi/Receiver;)V", "v", 517)
	reg("javax/sound/midi/Transmitter", "getReceiver", "()Ljavax/sound/midi/Receiver;", "l", 518)
	reg("javax/sound/midi/MidiDeviceTransmitter", "getReceiver", "()Ljavax/sound/midi/Receiver;", "l", 518)
	reg("javax/sound/midi/Transmitter", "close", "()V", "v", 519)
	reg("javax/sound/midi/MidiDeviceTransmitter", "close", "()V", "v", 519)
	reg("javax/sound/midi/MidiDeviceTransmitter", "getMidiDevice", "()Ljavax/sound/midi/MidiDevice;", "l", 520)
	reg("javax/sound/midi/MidiChannel", "noteOn", "(II)V", "v", 521)
	reg("javax/sound/midi/MidiChannel", "noteOff", "(II)V", "v", 522)
	reg("javax/sound/midi/MidiChannel", "noteOff", "(I)V", "v", 523)
	reg("javax/sound/midi/MidiChannel", "setPolyPressure", "(II)V", "v", 524)
	reg("javax/sound/midi/MidiChannel", "getPolyPressure", "(I)I", "i", 525)
	reg("javax/sound/midi/MidiChannel", "setChannelPressure", "(I)V", "v", 526)
	reg("javax/sound/midi/MidiChannel", "getChannelPressure", "()I", "i", 527)
	reg("javax/sound/midi/MidiChannel", "controlChange", "(II)V", "v", 528)
	reg("javax/sound/midi/MidiChannel", "getController", "(I)I", "i", 529)
	reg("javax/sound/midi/MidiChannel", "programChange", "(I)V", "v", 530)
	reg("javax/sound/midi/MidiChannel", "programChange", "(II)V", "v", 531)
	reg("javax/sound/midi/MidiChannel", "getProgram", "()I", "i", 532)
	reg("javax/sound/midi/MidiChannel", "setPitchBend", "(I)V", "v", 533)
	reg("javax/sound/midi/MidiChannel", "getPitchBend", "()I", "i", 534)
	reg("javax/sound/midi/MidiChannel", "resetAllControllers", "()V", "v", 535)
	reg("javax/sound/midi/MidiChannel", "allNotesOff", "()V", "v", 536)
	reg("javax/sound/midi/MidiChannel", "allSoundOff", "()V", "v", 537)
	reg("javax/sound/midi/MidiChannel", "localControl", "(Z)Z", "i", 538)
	reg("javax/sound/midi/MidiChannel", "setMono", "(Z)V", "v", 539)
	reg("javax/sound/midi/MidiChannel", "getMono", "()Z", "i", 540)
	reg("javax/sound/midi/MidiChannel", "setOmni", "(Z)V", "v", 541)
	reg("javax/sound/midi/MidiChannel", "getOmni", "()Z", "i", 542)
	reg("javax/sound/midi/MidiChannel", "setMute", "(Z)V", "v", 543)
	reg("javax/sound/midi/MidiChannel", "getMute", "()Z", "i", 544)
	reg("javax/sound/midi/MidiChannel", "setSolo", "(Z)V", "v", 545)
	reg("javax/sound/midi/MidiChannel", "getSolo", "()Z", "i", 546)
	reg("javax/sound/midi/Sequencer$SyncMode", "<init>", "(Ljava/lang/String;)V", "v", 547)
	reg("javax/sound/midi/Sequencer$SyncMode", "equals", "(Ljava/lang/Object;)Z", "i", 315)
	reg("javax/sound/midi/Sequencer$SyncMode", "hashCode", "()I", "i", 316)
	reg("javax/sound/midi/Sequencer$SyncMode", "toString", "()Ljava/lang/String;", "l", 317)
	reg("javax/sound/midi/Soundbank", "getName", "()Ljava/lang/String;", "l", 548)
	reg("javax/sound/midi/Soundbank", "getVersion", "()Ljava/lang/String;", "l", 549)
	reg("javax/sound/midi/Soundbank", "getVendor", "()Ljava/lang/String;", "l", 550)
	reg("javax/sound/midi/Soundbank", "getDescription", "()Ljava/lang/String;", "l", 551)
	reg("javax/sound/midi/Soundbank", "getResources", "()[Ljavax/sound/midi/SoundbankResource;", "l", 552)
	reg("javax/sound/midi/Soundbank", "getInstruments", "()[Ljavax/sound/midi/Instrument;", "l", 553)
	reg("javax/sound/midi/Soundbank", "getInstrument", "(Ljavax/sound/midi/Patch;)Ljavax/sound/midi/Instrument;", "l", 554)
	reg("javax/sound/midi/Patch", "<init>", "(II)V", "v", 555)
	reg("javax/sound/midi/Patch", "getBank", "()I", "i", 556)
	reg("javax/sound/midi/Patch", "getProgram", "()I", "i", 557)
	reg("javax/sound/midi/SoundbankResource", "<init>", "(Ljavax/sound/midi/Soundbank;Ljava/lang/String;Ljava/lang/Class;)V", "v", 558)
	reg("javax/sound/midi/SoundbankResource", "getSoundbank", "()Ljavax/sound/midi/Soundbank;", "l", 559)
	reg("javax/sound/midi/SoundbankResource", "getName", "()Ljava/lang/String;", "l", 560)
	reg("javax/sound/midi/SoundbankResource", "getDataClass", "()Ljava/lang/Class;", "l", 561)
	reg("javax/sound/midi/SoundbankResource", "getData", "()Ljava/lang/Object;", "l", 562)
	reg("javax/sound/midi/Instrument", "<init>", "(Ljavax/sound/midi/Soundbank;Ljavax/sound/midi/Patch;Ljava/lang/String;Ljava/lang/Class;)V", "v", 563)
	reg("javax/sound/midi/Instrument", "getPatch", "()Ljavax/sound/midi/Patch;", "l", 564)
	reg("javax/sound/midi/MetaEventListener", "meta", "(Ljavax/sound/midi/MetaMessage;)V", "v", 565)
	reg("javax/sound/midi/ControllerEventListener", "controlChange", "(Ljavax/sound/midi/ShortMessage;)V", "v", 566)
}

func psArgCount(desc string) int {
	n := 0
	i := 1
	for i < len(desc) && desc[i] != ')' {
		if desc[i] == '[' {
			i++
			continue
		}
		if desc[i] == 'L' {
			for i < len(desc) && desc[i] != ';' {
				i++
			}
			i++
			n++
			continue
		}
		i++
		n++
	}
	return n
}
