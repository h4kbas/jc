/* Generated print/sound operation ids and constant tables. */
#ifndef JC_PS_CONSTS_H
#define JC_PS_CONSTS_H
#define PS_pr_Doc_getDocFlavor 0
#define PS_pr_Doc_getPrintData 1
#define PS_pr_Doc_getAttributes 2
#define PS_pr_Doc_getReaderForText 3
#define PS_pr_Doc_getStreamForBytes 4
#define PS_pr_SimpleDoc_init 5
#define PS_pr_SimpleDoc_getDocFlavor 6
#define PS_pr_SimpleDoc_getPrintData 7
#define PS_pr_SimpleDoc_getAttributes 8
#define PS_pr_SimpleDoc_getReaderForText 9
#define PS_pr_SimpleDoc_getStreamForBytes 10
#define PS_pr_MultiDoc_getDoc 11
#define PS_pr_MultiDoc_next 12
#define PS_pr_MultiDocPrintJob_print 13
#define PS_pr_DocFlavor_init 14
#define PS_pr_DocFlavor_STRING_init 15
#define PS_pr_DocFlavor_BYTE_ARRAY_init 16
#define PS_pr_DocFlavor_INPUT_STREAM_init 17
#define PS_pr_DocFlavor_URL_init 18
#define PS_pr_DocFlavor_CHAR_ARRAY_init 19
#define PS_pr_DocFlavor_READER_init 20
#define PS_pr_DocFlavor_SERVICE_FORMATTED_init 21
#define PS_pr_DocFlavor_getMimeType 22
#define PS_pr_DocFlavor_getMediaType 23
#define PS_pr_DocFlavor_getMediaSubtype 24
#define PS_pr_DocFlavor_getParameter 25
#define PS_pr_DocFlavor_getRepresentationClassName 26
#define PS_pr_DocFlavor_toString 27
#define PS_pr_DocFlavor_hashCode 28
#define PS_pr_DocFlavor_equals 29
#define PS_PrintService_getName 30
#define PS_PrintService_createPrintJob 31
#define PS_PrintService_addListener 32
#define PS_PrintService_removeListener 33
#define PS_PrintService_getAttributes 34
#define PS_PrintService_getAttribute 35
#define PS_PrintService_getSupportedDocFlavors 36
#define PS_PrintService_isDocFlavorSupported 37
#define PS_PrintService_getSupportedAttributeCategories 38
#define PS_PrintService_isAttributeCategorySupported 39
#define PS_PrintService_getDefaultAttributeValue 40
#define PS_PrintService_getSupportedAttributeValues 41
#define PS_PrintService_isAttributeValueSupported 42
#define PS_PrintService_getUnsupportedAttributes 43
#define PS_PrintService_getServiceUIFactory 44
#define PS_PrintService_equals 45
#define PS_PrintService_hashCode 46
#define PS_DocPrintJob_getPrintService 47
#define PS_DocPrintJob_getAttributes 48
#define PS_DocPrintJob_addListener 49
#define PS_DocPrintJob_removeListener 50
#define PS_DocPrintJob_addAttrListener 51
#define PS_DocPrintJob_removeAttrListener 52
#define PS_DocPrintJob_print 53
#define PS_pr_MultiDocPrintService_createMultiDocPrintJob 54
#define PS_pr_StreamPrintService_init 55
#define PS_pr_StreamPrintService_getOutputStream 56
#define PS_StreamPrintService_getOutputFormat 57
#define PS_StreamPrintService_dispose 58
#define PS_StreamPrintService_isDisposed 59
#define PS_SSFactory_init 60
#define PS_pr_StreamPrintServiceFactory_lookupStreamPrintServiceFactories 61
#define PS_SSFactory_getOutputFormat 62
#define PS_SSFactory_getSupportedDocFlavors 63
#define PS_SSFactory_getPrintService 64
#define PS_pr_PrintServiceLookup_init 65
#define PS_pr_PrintServiceLookup_lookupPrintServices 66
#define PS_pr_PrintServiceLookup_lookupMultiDocPrintServices 67
#define PS_pr_PrintServiceLookup_lookupDefaultPrintService 68
#define PS_pr_PrintServiceLookup_registerServiceProvider 69
#define PS_pr_PrintServiceLookup_registerService 70
#define PS_pr_PrintServiceLookup_getPrintServices 71
#define PS_pr_PrintServiceLookup_getPrintServices_2 72
#define PS_pr_PrintServiceLookup_getMultiDocPrintServices 73
#define PS_pr_PrintServiceLookup_getDefaultPrintService 74
#define PS_pr_ServiceUIFactory_init 75
#define PS_pr_ServiceUIFactory_getUI 76
#define PS_pr_PrintException_init 77
#define PS_pr_PrintException_init_2 78
#define PS_pr_PrintException_init_3 79
#define PS_pr_PrintException_init_4 80
#define PS_pr_PrintException_getException 81
#define PS_pr_attribute_Attribute_getName 82
#define PS_pr_attribute_Attribute_getCategory 83
#define PS_AttrSet_get 84
#define PS_AttrSet_add 85
#define PS_AttrSet_removeClass 86
#define PS_AttrSet_removeAttr 87
#define PS_AttrSet_containsKey 88
#define PS_AttrSet_containsValue 89
#define PS_AttrSet_addAll 90
#define PS_AttrSet_size 91
#define PS_AttrSet_toArray 92
#define PS_AttrSet_clear 93
#define PS_AttrSet_isEmpty 94
#define PS_AttrSet_equals 95
#define PS_AttrSet_hashCode 96
#define PS_AttrSet_init 97
#define PS_AttrSet_initAttr 98
#define PS_AttrSet_initSet 99
#define PS_AttrSet_initArr 100
#define PS_AttrSet_initAttrClass 101
#define PS_AttrSet_initClass 102
#define PS_AttrSet_initArrClass 103
#define PS_AttrSet_initSetClass 104
#define PS_AttrSet_initArr2 105
#define PS_pr_attribute_HashAttributeSet_clone 106
#define PS_IntSyntax_init 107
#define PS_IntSyntax_init3 108
#define PS_IntSyntax_getValue 109
#define PS_Syntax_equals 110
#define PS_IntSyntax_hashCode 111
#define PS_IntSyntax_toString 112
#define PS_Attr_getCategory 113
#define PS_Attr_getName 114
#define PS_TextSyntax_init 115
#define PS_TextSyntax_getValue 116
#define PS_TextSyntax_getLocale 117
#define PS_TextSyntax_hashCode 118
#define PS_TextSyntax_toString 119
#define PS_DateSyntax_init 120
#define PS_DateSyntax_getValue 121
#define PS_Syntax_hashCode 122
#define PS_Syntax_toString 123
#define PS_EnumSyntax_init 124
#define PS_EnumSyntax_getValue 125
#define PS_Syntax_clone 126
#define PS_EnumSyntax_toString 127
#define PS_Size2D_initF 128
#define PS_Size2D_initI 129
#define PS_Size2D_getSize 130
#define PS_Size2D_getX 131
#define PS_Size2D_getY 132
#define PS_Size2D_toString2 133
#define PS_Size2D_toString 134
#define PS_Size2D_getXum 135
#define PS_Size2D_getYum 136
#define PS_MediaSize_initFName 137
#define PS_MediaSize_initIName 138
#define PS_MediaSize_getName 139
#define PS_MediaSize_forName 140
#define PS_MediaSize_find 141
#define PS_UriSyntax_init 142
#define PS_UriSyntax_getURI 143
#define PS_pr_event_PrintEvent_init 144
#define PS_pr_event_PrintEvent_toString 145
#define PS_pr_event_PrintJobEvent_init 146
#define PS_pr_event_PrintJobEvent_getPrintEventType 147
#define PS_pr_event_PrintJobEvent_getPrintJob 148
#define PS_pr_event_PrintJobAttributeEvent_init 149
#define PS_pr_event_PrintJobAttributeEvent_getPrintJob 150
#define PS_pr_event_PrintJobAttributeEvent_getAttributes 151
#define PS_pr_event_PrintServiceAttributeEvent_init 152
#define PS_pr_event_PrintServiceAttributeEvent_getPrintService 153
#define PS_pr_event_PrintServiceAttributeEvent_getAttributes 154
#define PS_pr_event_PrintJobListener_printDataTransferCompleted 155
#define PS_pr_event_PrintJobListener_printJobCompleted 156
#define PS_pr_event_PrintJobListener_printJobFailed 157
#define PS_pr_event_PrintJobListener_printJobCanceled 158
#define PS_pr_event_PrintJobListener_printJobNoMoreEvents 159
#define PS_pr_event_PrintJobListener_printJobRequiresAttention 160
#define PS_PrintJobAttrListener_update 161
#define PS_PrintSvcAttrListener_update 162
#define PS_snd_UnsupportedAudioFileException_init 163
#define PS_ThrowableInitString 164
#define PS_snd_LineUnavailableException_init 165
#define PS_midi_InvalidMidiDataException_init 166
#define PS_midi_MidiUnavailableException_init 167
#define PS_snd_AudioFormat_init 168
#define PS_snd_AudioFormat_init_2 169
#define PS_snd_AudioFormat_init_3 170
#define PS_snd_AudioFormat_getEncoding 171
#define PS_snd_AudioFormat_getSampleRate 172
#define PS_snd_AudioFormat_getSampleSizeInBits 173
#define PS_snd_AudioFormat_getChannels 174
#define PS_snd_AudioFormat_getFrameSize 175
#define PS_snd_AudioFormat_getFrameRate 176
#define PS_snd_AudioFormat_isBigEndian 177
#define PS_snd_AudioFormat_properties 178
#define PS_snd_AudioFormat_getProperty 179
#define PS_snd_AudioFormat_matches 180
#define PS_snd_AudioFormat_toString 181
#define PS_snd_AudioFormat_Encoding_init 182
#define PS_snd_AudioFormat_Encoding_equals 183
#define PS_snd_AudioFormat_Encoding_hashCode 184
#define PS_snd_AudioFormat_Encoding_toString 185
#define PS_snd_AudioInputStream_init 186
#define PS_snd_AudioInputStream_init_2 187
#define PS_snd_AudioInputStream_getFormat 188
#define PS_snd_AudioInputStream_getFrameLength 189
#define PS_snd_AudioInputStream_read 190
#define PS_snd_AudioInputStream_read_2 191
#define PS_snd_AudioInputStream_read_3 192
#define PS_snd_AudioInputStream_skip 193
#define PS_snd_AudioInputStream_available 194
#define PS_snd_AudioInputStream_close 195
#define PS_snd_AudioInputStream_mark 196
#define PS_snd_AudioInputStream_reset 197
#define PS_snd_AudioInputStream_markSupported 198
#define PS_snd_AudioSystem_getMixerInfo 199
#define PS_snd_AudioSystem_getMixer 200
#define PS_snd_AudioSystem_getSourceLineInfo 201
#define PS_snd_AudioSystem_getTargetLineInfo 202
#define PS_snd_AudioSystem_isLineSupported 203
#define PS_snd_AudioSystem_getLine 204
#define PS_snd_AudioSystem_getClip 205
#define PS_snd_AudioSystem_getClip_2 206
#define PS_snd_AudioSystem_getSourceDataLine 207
#define PS_snd_AudioSystem_getSourceDataLine_2 208
#define PS_snd_AudioSystem_getTargetDataLine 209
#define PS_snd_AudioSystem_getTargetDataLine_2 210
#define PS_snd_AudioSystem_getTargetEncodings 211
#define PS_snd_AudioSystem_getTargetEncodings_2 212
#define PS_snd_AudioSystem_isConversionSupported 213
#define PS_snd_AudioSystem_getAudioInputStream 214
#define PS_snd_AudioSystem_getTargetFormats 215
#define PS_snd_AudioSystem_isConversionSupported_2 216
#define PS_snd_AudioSystem_getAudioInputStream_2 217
#define PS_snd_AudioSystem_getAudioFileFormat 218
#define PS_snd_AudioSystem_getAudioFileFormat_2 219
#define PS_snd_AudioSystem_getAudioFileFormat_3 220
#define PS_snd_AudioSystem_getAudioInputStream_3 221
#define PS_snd_AudioSystem_getAudioInputStream_4 222
#define PS_snd_AudioSystem_getAudioInputStream_5 223
#define PS_snd_AudioSystem_getAudioFileTypes 224
#define PS_snd_AudioSystem_isFileTypeSupported 225
#define PS_snd_AudioSystem_getAudioFileTypes_2 226
#define PS_snd_AudioSystem_isFileTypeSupported_2 227
#define PS_snd_AudioSystem_write 228
#define PS_snd_AudioSystem_write_2 229
#define PS_snd_AudioFileFormat_init 230
#define PS_snd_AudioFileFormat_init_2 231
#define PS_snd_AudioFileFormat_getType 232
#define PS_snd_AudioFileFormat_getByteLength 233
#define PS_snd_AudioFileFormat_getFormat 234
#define PS_snd_AudioFileFormat_getFrameLength 235
#define PS_AFF_properties 236
#define PS_AFF_getProperty 237
#define PS_snd_AudioFileFormat_toString 238
#define PS_snd_AudioFileFormat_Type_init 239
#define PS_snd_AudioFileFormat_Type_equals 240
#define PS_snd_AudioFileFormat_Type_hashCode 241
#define PS_snd_AudioFileFormat_Type_toString 242
#define PS_snd_AudioFileFormat_Type_getExtension 243
#define PS_Line_getLineInfo 244
#define PS_Line_open0 245
#define PS_Line_close 246
#define PS_Line_isOpen 247
#define PS_Line_getControls 248
#define PS_Line_isControlSupported 249
#define PS_Line_getControl 250
#define PS_Line_addListener 251
#define PS_Line_removeListener 252
#define PS_DataLine_drain 253
#define PS_DataLine_flush 254
#define PS_DataLine_start 255
#define PS_DataLine_stop 256
#define PS_DataLine_isRunning 257
#define PS_DataLine_isActive 258
#define PS_DataLine_getFormat 259
#define PS_DataLine_getBufferSize 260
#define PS_DataLine_available 261
#define PS_DataLine_getFramePosition 262
#define PS_DataLine_getLongFramePosition 263
#define PS_DataLine_getMicrosecondPosition 264
#define PS_DataLine_getLevel 265
#define PS_Source_open 266
#define PS_Source_write 267
#define PS_Target_open 268
#define PS_Target_read 269
#define PS_Clip_open 270
#define PS_Clip_getFrameLength 271
#define PS_Clip_getMicrosecondLength 272
#define PS_Clip_setFramePosition 273
#define PS_Clip_setMicrosecondPosition 274
#define PS_Clip_setLoopPoints 275
#define PS_Clip_loop 276
#define PS_Mixer_getMixerInfo 277
#define PS_Mixer_getSourceLineInfo 278
#define PS_Mixer_getTargetLineInfo 279
#define PS_Mixer_isLineSupported 280
#define PS_Mixer_getLine 281
#define PS_Mixer_getMaxLines 282
#define PS_Mixer_getSourceLines 283
#define PS_Mixer_getTargetLines 284
#define PS_Mixer_synchronize 285
#define PS_Mixer_unsynchronize 286
#define PS_Mixer_isSynchronizationSupported 287
#define PS_Mixer_getLineInfo 288
#define PS_Mixer_open0 289
#define PS_Mixer_close 290
#define PS_Mixer_isOpen 291
#define PS_Mixer_getControls 292
#define PS_Mixer_isControlSupported 293
#define PS_Mixer_getControl 294
#define PS_Mixer_addListener 295
#define PS_Mixer_removeListener 296
#define PS_snd_Line_Info_init 297
#define PS_snd_Line_Info_getLineClass 298
#define PS_snd_Line_Info_matches 299
#define PS_snd_Line_Info_toString 300
#define PS_snd_DataLine_Info_init 301
#define PS_snd_DataLine_Info_init_2 302
#define PS_snd_DataLine_Info_init_3 303
#define PS_snd_DataLine_Info_getFormats 304
#define PS_snd_DataLine_Info_isFormatSupported 305
#define PS_snd_DataLine_Info_getMinBufferSize 306
#define PS_snd_DataLine_Info_getMaxBufferSize 307
#define PS_DataLineInfo_matches 308
#define PS_DataLineInfo_toString 309
#define PS_snd_Mixer_Info_init 310
#define PS_Info_getName 311
#define PS_Info_getVendor 312
#define PS_Info_getDescription 313
#define PS_Info_getVersion 314
#define PS_Info_equals 315
#define PS_Info_hashCode 316
#define PS_Info_toString 317
#define PS_snd_LineEvent_init 318
#define PS_snd_LineEvent_getLine 319
#define PS_snd_LineEvent_getType 320
#define PS_snd_LineEvent_getFramePosition 321
#define PS_snd_LineEvent_toString 322
#define PS_snd_LineEvent_Type_init 323
#define PS_snd_LineEvent_Type_equals 324
#define PS_snd_LineEvent_Type_hashCode 325
#define PS_snd_LineEvent_Type_toString 326
#define PS_snd_LineListener_update 327
#define PS_snd_Control_init 328
#define PS_snd_Control_getType 329
#define PS_Control_toString 330
#define PS_ControlType_init 331
#define PS_ControlType_init_ControlType 332
#define PS_ControlType_init_BooleanControlType 333
#define PS_ControlType_init_FloatControlType 334
#define PS_ControlType_init_EnumControlType 335
#define PS_ControlType_init_CompoundControlType 336
#define PS_snd_BooleanControl_init 337
#define PS_BooleanControl_init2 338
#define PS_snd_BooleanControl_setValue 339
#define PS_snd_BooleanControl_getValue 340
#define PS_snd_BooleanControl_getStateLabel 341
#define PS_snd_FloatControl_init 342
#define PS_FloatControl_init2 343
#define PS_snd_FloatControl_setValue 344
#define PS_snd_FloatControl_getValue 345
#define PS_snd_FloatControl_getMaximum 346
#define PS_snd_FloatControl_getMinimum 347
#define PS_FloatControl_getUnits 348
#define PS_snd_FloatControl_getMinLabel 349
#define PS_snd_FloatControl_getMidLabel 350
#define PS_snd_FloatControl_getMaxLabel 351
#define PS_snd_FloatControl_getPrecision 352
#define PS_snd_FloatControl_getUpdatePeriod 353
#define PS_snd_FloatControl_shift 354
#define PS_snd_EnumControl_init 355
#define PS_snd_EnumControl_setValue 356
#define PS_EnumControl_getValue 357
#define PS_snd_EnumControl_getValues 358
#define PS_snd_CompoundControl_init 359
#define PS_snd_CompoundControl_getMemberControls 360
#define PS_midi_MidiMessage_init 361
#define PS_MidiMessage_setMessage 362
#define PS_MidiMessage_getMessage 363
#define PS_MidiMessage_getStatus 364
#define PS_MidiMessage_getLength 365
#define PS_MidiMessage_clone 366
#define PS_midi_ShortMessage_init 367
#define PS_midi_ShortMessage_init_2 368
#define PS_ShortMessage_init2 369
#define PS_ShortMessage_init3 370
#define PS_ShortMessage_init4 371
#define PS_ShortMessage_initBytes 372
#define PS_ShortMessage_set1 373
#define PS_ShortMessage_set2 374
#define PS_ShortMessage_set3 375
#define PS_ShortMessage_set4 376
#define PS_midi_ShortMessage_getChannel 377
#define PS_midi_ShortMessage_getCommand 378
#define PS_midi_ShortMessage_getData1 379
#define PS_midi_ShortMessage_getData2 380
#define PS_midi_MetaMessage_init 381
#define PS_midi_MetaMessage_init_2 382
#define PS_MetaMessage_initBytes 383
#define PS_MetaMessage_set 384
#define PS_midi_MetaMessage_getType 385
#define PS_MetaMessage_getData 386
#define PS_midi_SysexMessage_init 387
#define PS_midi_SysexMessage_init_2 388
#define PS_Sysex_init3 389
#define PS_Sysex_initBytes 390
#define PS_Sysex_set2 391
#define PS_Sysex_set3 392
#define PS_Sysex_getData 393
#define PS_midi_MidiEvent_init 394
#define PS_midi_MidiEvent_getMessage 395
#define PS_midi_MidiEvent_setTick 396
#define PS_midi_MidiEvent_getTick 397
#define PS_midi_Track_add 398
#define PS_midi_Track_remove 399
#define PS_midi_Track_get 400
#define PS_midi_Track_size 401
#define PS_midi_Track_ticks 402
#define PS_midi_Sequence_init 403
#define PS_midi_Sequence_init_2 404
#define PS_midi_Sequence_getDivisionType 405
#define PS_midi_Sequence_getResolution 406
#define PS_midi_Sequence_createTrack 407
#define PS_midi_Sequence_deleteTrack 408
#define PS_midi_Sequence_getTracks 409
#define PS_midi_Sequence_getMicrosecondLength 410
#define PS_midi_Sequence_getTickLength 411
#define PS_midi_Sequence_getPatchList 412
#define PS_midi_MidiFileFormat_init 413
#define PS_MFF_initMap 414
#define PS_midi_MidiFileFormat_getType 415
#define PS_midi_MidiFileFormat_getDivisionType 416
#define PS_midi_MidiFileFormat_getResolution 417
#define PS_midi_MidiFileFormat_getByteLength 418
#define PS_midi_MidiFileFormat_getMicrosecondLength 419
#define PS_MFF_properties 420
#define PS_MFF_getProperty 421
#define PS_midi_MidiSystem_getMidiDeviceInfo 422
#define PS_midi_MidiSystem_getMidiDevice 423
#define PS_midi_MidiSystem_getReceiver 424
#define PS_midi_MidiSystem_getTransmitter 425
#define PS_midi_MidiSystem_getSynthesizer 426
#define PS_midi_MidiSystem_getSequencer 427
#define PS_midi_MidiSystem_getSequencer_2 428
#define PS_midi_MidiSystem_getSoundbank 429
#define PS_midi_MidiSystem_getSoundbank_2 430
#define PS_midi_MidiSystem_getSoundbank_3 431
#define PS_midi_MidiSystem_getMidiFileFormat 432
#define PS_midi_MidiSystem_getMidiFileFormat_2 433
#define PS_midi_MidiSystem_getMidiFileFormat_3 434
#define PS_midi_MidiSystem_getSequence 435
#define PS_midi_MidiSystem_getSequence_2 436
#define PS_midi_MidiSystem_getSequence_3 437
#define PS_midi_MidiSystem_getMidiFileTypes 438
#define PS_midi_MidiSystem_isFileTypeSupported 439
#define PS_midi_MidiSystem_getMidiFileTypes_2 440
#define PS_midi_MidiSystem_isFileTypeSupported_2 441
#define PS_midi_MidiSystem_write 442
#define PS_midi_MidiSystem_write_2 443
#define PS_midi_MidiDevice_Info_init 444
#define PS_MidiDevice_getDeviceInfo 445
#define PS_MidiDevice_open0 446
#define PS_MidiDevice_close 447
#define PS_MidiDevice_isOpen 448
#define PS_MidiDevice_getMicrosecondPosition 449
#define PS_MidiDevice_getMaxReceivers 450
#define PS_MidiDevice_getMaxTransmitters 451
#define PS_MidiDevice_getReceiver 452
#define PS_MidiDevice_getReceivers 453
#define PS_MidiDevice_getTransmitter 454
#define PS_MidiDevice_getTransmitters 455
#define PS_Sequencer_setSequence 456
#define PS_Sequencer_setSequenceStream 457
#define PS_Sequencer_getSequence 458
#define PS_Sequencer_start 459
#define PS_Sequencer_stop 460
#define PS_Sequencer_isRunning 461
#define PS_Sequencer_startRecording 462
#define PS_Sequencer_stopRecording 463
#define PS_Sequencer_isRecording 464
#define PS_Sequencer_recordEnable 465
#define PS_Sequencer_recordDisable 466
#define PS_Sequencer_getTempoInBPM 467
#define PS_Sequencer_setTempoInBPM 468
#define PS_Sequencer_getTempoInMPQ 469
#define PS_Sequencer_setTempoInMPQ 470
#define PS_Sequencer_setTempoFactor 471
#define PS_Sequencer_getTempoFactor 472
#define PS_Sequencer_getTickLength 473
#define PS_Sequencer_getTickPosition 474
#define PS_Sequencer_setTickPosition 475
#define PS_Sequencer_getMicrosecondLength 476
#define PS_Sequencer_getMicrosecondPosition2 477
#define PS_Sequencer_setMicrosecondPosition 478
#define PS_Sequencer_setMasterSyncMode 479
#define PS_Sequencer_getMasterSyncMode 480
#define PS_Sequencer_getMasterSyncModes 481
#define PS_Sequencer_setSlaveSyncMode 482
#define PS_Sequencer_getSlaveSyncMode 483
#define PS_Sequencer_getSlaveSyncModes 484
#define PS_Sequencer_setTrackMute 485
#define PS_Sequencer_getTrackMute 486
#define PS_Sequencer_setTrackSolo 487
#define PS_Sequencer_getTrackSolo 488
#define PS_Sequencer_addMeta 489
#define PS_Sequencer_removeMeta 490
#define PS_Sequencer_addController 491
#define PS_Sequencer_removeController 492
#define PS_Sequencer_setLoopStart 493
#define PS_Sequencer_getLoopStart 494
#define PS_Sequencer_setLoopEnd 495
#define PS_Sequencer_getLoopEnd 496
#define PS_Sequencer_setLoopCount 497
#define PS_Sequencer_getLoopCount 498
#define PS_Synthesizer_getMaxPolyphony 499
#define PS_Synthesizer_getLatency 500
#define PS_Synthesizer_getChannels 501
#define PS_Synthesizer_getVoiceStatus 502
#define PS_Synthesizer_isSoundbankSupported 503
#define PS_Synthesizer_loadInstrument 504
#define PS_Synthesizer_unloadInstrument 505
#define PS_Synthesizer_remapInstrument 506
#define PS_Synthesizer_getDefaultSoundbank 507
#define PS_Synthesizer_getAvailableInstruments 508
#define PS_Synthesizer_getLoadedInstruments 509
#define PS_Synthesizer_loadAllInstruments 510
#define PS_Synthesizer_unloadAllInstruments 511
#define PS_Synthesizer_loadInstruments 512
#define PS_Synthesizer_unloadInstruments 513
#define PS_Receiver_send 514
#define PS_Receiver_close 515
#define PS_MidiDeviceReceiver_getMidiDevice 516
#define PS_Transmitter_setReceiver 517
#define PS_Transmitter_getReceiver 518
#define PS_Transmitter_close 519
#define PS_MidiDeviceTransmitter_getMidiDevice 520
#define PS_MidiChannel_noteOn 521
#define PS_MidiChannel_noteOff 522
#define PS_MidiChannel_noteOff1 523
#define PS_MidiChannel_setPolyPressure 524
#define PS_MidiChannel_getPolyPressure 525
#define PS_MidiChannel_setChannelPressure 526
#define PS_MidiChannel_getChannelPressure 527
#define PS_MidiChannel_controlChange 528
#define PS_MidiChannel_getController 529
#define PS_MidiChannel_pc1 530
#define PS_MidiChannel_pc2 531
#define PS_MidiChannel_getProgram 532
#define PS_MidiChannel_setPitchBend 533
#define PS_MidiChannel_getPitchBend 534
#define PS_MidiChannel_resetAllControllers 535
#define PS_MidiChannel_allNotesOff 536
#define PS_MidiChannel_allSoundOff 537
#define PS_MidiChannel_localControl 538
#define PS_MidiChannel_setMono 539
#define PS_MidiChannel_getMono 540
#define PS_MidiChannel_setOmni 541
#define PS_MidiChannel_getOmni 542
#define PS_MidiChannel_setMute 543
#define PS_MidiChannel_getMute 544
#define PS_MidiChannel_setSolo 545
#define PS_MidiChannel_getSolo 546
#define PS_midi_Sequencer_SyncMode_init 547
#define PS_SB_getName 548
#define PS_SB_getVersion 549
#define PS_SB_getVendor 550
#define PS_SB_getDescription 551
#define PS_SB_getResources 552
#define PS_SB_getInstruments 553
#define PS_SB_getInstrument 554
#define PS_midi_Patch_init 555
#define PS_midi_Patch_getBank 556
#define PS_midi_Patch_getProgram 557
#define PS_midi_SoundbankResource_init 558
#define PS_midi_SoundbankResource_getSoundbank 559
#define PS_SBR_getName 560
#define PS_midi_SoundbankResource_getDataClass 561
#define PS_SBR_getData 562
#define PS_midi_Instrument_init 563
#define PS_midi_Instrument_getPatch 564
#define PS_midi_MetaEventListener_meta 565
#define PS_midi_ControllerEventListener_controlChange 566
static const char *ps_obj_specs[] = {
	"flavor|STRING|text/plain; charset=\"utf-16\"|java.lang.String",
	"flavor|STRING|text/html; charset=\"utf-16\"|java.lang.String",
	"flavor|BYTE_ARRAY|text/plain; charset=\"us-ascii\"|[B",
	"flavor|BYTE_ARRAY|text/plain; charset=\"utf-8\"|[B",
	"flavor|BYTE_ARRAY|text/plain; charset=\"utf-16\"|[B",
	"flavor|BYTE_ARRAY|text/plain; charset=\"utf-16be\"|[B",
	"flavor|BYTE_ARRAY|text/plain; charset=\"utf-16le\"|[B",
	"flavor|BYTE_ARRAY|text/plain; charset=\"us-ascii\"|[B",
	"flavor|BYTE_ARRAY|text/html; charset=\"us-ascii\"|[B",
	"flavor|BYTE_ARRAY|text/html; charset=\"utf-8\"|[B",
	"flavor|BYTE_ARRAY|text/html; charset=\"utf-16\"|[B",
	"flavor|BYTE_ARRAY|text/html; charset=\"utf-16be\"|[B",
	"flavor|BYTE_ARRAY|text/html; charset=\"utf-16le\"|[B",
	"flavor|BYTE_ARRAY|text/html; charset=\"us-ascii\"|[B",
	"flavor|BYTE_ARRAY|application/pdf|[B",
	"flavor|BYTE_ARRAY|application/postscript|[B",
	"flavor|BYTE_ARRAY|application/vnd.hp-PCL|[B",
	"flavor|BYTE_ARRAY|image/gif|[B",
	"flavor|BYTE_ARRAY|image/jpeg|[B",
	"flavor|BYTE_ARRAY|image/png|[B",
	"flavor|BYTE_ARRAY|application/octet-stream|[B",
	"flavor|INPUT_STREAM|text/plain; charset=\"us-ascii\"|java.io.InputStream",
	"flavor|INPUT_STREAM|text/plain; charset=\"utf-8\"|java.io.InputStream",
	"flavor|INPUT_STREAM|text/plain; charset=\"utf-16\"|java.io.InputStream",
	"flavor|INPUT_STREAM|text/plain; charset=\"utf-16be\"|java.io.InputStream",
	"flavor|INPUT_STREAM|text/plain; charset=\"utf-16le\"|java.io.InputStream",
	"flavor|INPUT_STREAM|text/plain; charset=\"us-ascii\"|java.io.InputStream",
	"flavor|INPUT_STREAM|text/html; charset=\"us-ascii\"|java.io.InputStream",
	"flavor|INPUT_STREAM|text/html; charset=\"utf-8\"|java.io.InputStream",
	"flavor|INPUT_STREAM|text/html; charset=\"utf-16\"|java.io.InputStream",
	"flavor|INPUT_STREAM|text/html; charset=\"utf-16be\"|java.io.InputStream",
	"flavor|INPUT_STREAM|text/html; charset=\"utf-16le\"|java.io.InputStream",
	"flavor|INPUT_STREAM|text/html; charset=\"us-ascii\"|java.io.InputStream",
	"flavor|INPUT_STREAM|application/pdf|java.io.InputStream",
	"flavor|INPUT_STREAM|application/postscript|java.io.InputStream",
	"flavor|INPUT_STREAM|application/vnd.hp-PCL|java.io.InputStream",
	"flavor|INPUT_STREAM|image/gif|java.io.InputStream",
	"flavor|INPUT_STREAM|image/jpeg|java.io.InputStream",
	"flavor|INPUT_STREAM|image/png|java.io.InputStream",
	"flavor|INPUT_STREAM|application/octet-stream|java.io.InputStream",
	"flavor|URL|text/plain; charset=\"us-ascii\"|java.net.URL",
	"flavor|URL|text/plain; charset=\"utf-8\"|java.net.URL",
	"flavor|URL|text/html; charset=\"us-ascii\"|java.net.URL",
	"flavor|URL|text/html; charset=\"utf-8\"|java.net.URL",
	"flavor|URL|application/pdf|java.net.URL",
	"flavor|URL|application/postscript|java.net.URL",
	"flavor|URL|image/gif|java.net.URL",
	"flavor|URL|image/jpeg|java.net.URL",
	"flavor|URL|image/png|java.net.URL",
	"flavor|URL|application/octet-stream|java.net.URL",
	"flavor|CHAR_ARRAY|text/plain; charset=\"utf-16\"|[C",
	"flavor|CHAR_ARRAY|text/html; charset=\"utf-16\"|[C",
	"flavor|READER|text/plain; charset=\"utf-16\"|java.io.Reader",
	"flavor|READER|text/html; charset=\"utf-16\"|java.io.Reader",
	"flavor|SERVICE_FORMATTED|application/x-java-jvm-local-objectref; class=\"java.awt.print.Pageable\"|java.awt.print.Pageable",
	"flavor|SERVICE_FORMATTED|application/x-java-jvm-local-objectref; class=\"java.awt.print.Printable\"|java.awt.print.Printable",
	"enum|javax/print/attribute/standard/OrientationRequested|portrait|3",
	"enum|javax/print/attribute/standard/OrientationRequested|landscape|4",
	"enum|javax/print/attribute/standard/OrientationRequested|reverse-landscape|5",
	"enum|javax/print/attribute/standard/OrientationRequested|reverse-portrait|6",
	"enum|javax/print/attribute/standard/Chromaticity|monochrome|0",
	"enum|javax/print/attribute/standard/Chromaticity|color|1",
	"enum|javax/print/attribute/standard/PrintQuality|draft|3",
	"enum|javax/print/attribute/standard/PrintQuality|normal|4",
	"enum|javax/print/attribute/standard/PrintQuality|high|5",
	"enum|javax/print/attribute/standard/Sides|one-sided|0",
	"enum|javax/print/attribute/standard/Sides|two-sided-long-edge|1",
	"enum|javax/print/attribute/standard/Sides|two-sided-short-edge|2",
	"enum|javax/print/attribute/standard/Sides|two-sided-long-edge|1",
	"enum|javax/print/attribute/standard/Sides|two-sided-short-edge|2",
	"enum|javax/print/attribute/standard/Finishings|none|3",
	"enum|javax/print/attribute/standard/Finishings|staple|4",
	"enum|javax/print/attribute/standard/Finishings|cover|6",
	"enum|javax/print/attribute/standard/Finishings|bind|7",
	"enum|javax/print/attribute/standard/Finishings|saddle-stitch|8",
	"enum|javax/print/attribute/standard/Finishings|edge-stitch|9",
	"enum|javax/print/attribute/standard/Finishings|staple-top-left|20",
	"enum|javax/print/attribute/standard/Finishings|staple-bottom-left|21",
	"enum|javax/print/attribute/standard/Finishings|staple-top-right|22",
	"enum|javax/print/attribute/standard/Finishings|staple-bottom-right|23",
	"enum|javax/print/attribute/standard/Finishings|edge-stitch-left|24",
	"enum|javax/print/attribute/standard/Finishings|edge-stitch-top|25",
	"enum|javax/print/attribute/standard/Finishings|edge-stitch-right|26",
	"enum|javax/print/attribute/standard/Finishings|edge-stitch-bottom|27",
	"enum|javax/print/attribute/standard/Finishings|staple-dual-left|28",
	"enum|javax/print/attribute/standard/Finishings|staple-dual-top|29",
	"enum|javax/print/attribute/standard/Finishings|staple-dual-right|30",
	"enum|javax/print/attribute/standard/Finishings|staple-dual-bottom|31",
	"enum|javax/print/attribute/standard/SheetCollate|uncollated|0",
	"enum|javax/print/attribute/standard/SheetCollate|collated|1",
	"enum|javax/print/attribute/standard/PrinterState|unknown|0",
	"enum|javax/print/attribute/standard/PrinterState|idle|3",
	"enum|javax/print/attribute/standard/PrinterState|processing|4",
	"enum|javax/print/attribute/standard/PrinterState|stopped|5",
	"enum|javax/print/attribute/standard/PrinterIsAcceptingJobs|not-accepting-jobs|0",
	"enum|javax/print/attribute/standard/PrinterIsAcceptingJobs|accepting-jobs|1",
	"enum|javax/print/attribute/standard/ColorSupported|not-supported|0",
	"enum|javax/print/attribute/standard/ColorSupported|supported|1",
	"enum|javax/print/attribute/standard/JobState|unknown|0",
	"enum|javax/print/attribute/standard/JobState|pending|3",
	"enum|javax/print/attribute/standard/JobState|pending-held|4",
	"enum|javax/print/attribute/standard/JobState|processing|5",
	"enum|javax/print/attribute/standard/JobState|processing-stopped|6",
	"enum|javax/print/attribute/standard/JobState|canceled|7",
	"enum|javax/print/attribute/standard/JobState|aborted|8",
	"enum|javax/print/attribute/standard/JobState|completed|9",
	"enum|javax/print/attribute/standard/MediaSizeName|iso-a0|0",
	"enum|javax/print/attribute/standard/MediaSizeName|iso-a1|1",
	"enum|javax/print/attribute/standard/MediaSizeName|iso-a2|2",
	"enum|javax/print/attribute/standard/MediaSizeName|iso-a3|3",
	"enum|javax/print/attribute/standard/MediaSizeName|iso-a4|4",
	"enum|javax/print/attribute/standard/MediaSizeName|iso-a5|5",
	"enum|javax/print/attribute/standard/MediaSizeName|iso-a6|6",
	"enum|javax/print/attribute/standard/MediaSizeName|iso-a7|7",
	"enum|javax/print/attribute/standard/MediaSizeName|iso-a8|8",
	"enum|javax/print/attribute/standard/MediaSizeName|iso-a9|9",
	"enum|javax/print/attribute/standard/MediaSizeName|iso-a10|10",
	"enum|javax/print/attribute/standard/MediaSizeName|iso-b0|11",
	"enum|javax/print/attribute/standard/MediaSizeName|iso-b1|12",
	"enum|javax/print/attribute/standard/MediaSizeName|iso-b2|13",
	"enum|javax/print/attribute/standard/MediaSizeName|iso-b3|14",
	"enum|javax/print/attribute/standard/MediaSizeName|iso-b4|15",
	"enum|javax/print/attribute/standard/MediaSizeName|iso-b5|16",
	"enum|javax/print/attribute/standard/MediaSizeName|iso-b6|17",
	"enum|javax/print/attribute/standard/MediaSizeName|iso-b7|18",
	"enum|javax/print/attribute/standard/MediaSizeName|iso-b8|19",
	"enum|javax/print/attribute/standard/MediaSizeName|iso-b9|20",
	"enum|javax/print/attribute/standard/MediaSizeName|iso-b10|21",
	"enum|javax/print/attribute/standard/MediaSizeName|jis-b0|22",
	"enum|javax/print/attribute/standard/MediaSizeName|jis-b1|23",
	"enum|javax/print/attribute/standard/MediaSizeName|jis-b2|24",
	"enum|javax/print/attribute/standard/MediaSizeName|jis-b3|25",
	"enum|javax/print/attribute/standard/MediaSizeName|jis-b4|26",
	"enum|javax/print/attribute/standard/MediaSizeName|jis-b5|27",
	"enum|javax/print/attribute/standard/MediaSizeName|jis-b6|28",
	"enum|javax/print/attribute/standard/MediaSizeName|jis-b7|29",
	"enum|javax/print/attribute/standard/MediaSizeName|jis-b8|30",
	"enum|javax/print/attribute/standard/MediaSizeName|jis-b9|31",
	"enum|javax/print/attribute/standard/MediaSizeName|jis-b10|32",
	"enum|javax/print/attribute/standard/MediaSizeName|iso-c0|33",
	"enum|javax/print/attribute/standard/MediaSizeName|iso-c1|34",
	"enum|javax/print/attribute/standard/MediaSizeName|iso-c2|35",
	"enum|javax/print/attribute/standard/MediaSizeName|iso-c3|36",
	"enum|javax/print/attribute/standard/MediaSizeName|iso-c4|37",
	"enum|javax/print/attribute/standard/MediaSizeName|iso-c5|38",
	"enum|javax/print/attribute/standard/MediaSizeName|iso-c6|39",
	"enum|javax/print/attribute/standard/MediaSizeName|na-letter|40",
	"enum|javax/print/attribute/standard/MediaSizeName|na-legal|41",
	"enum|javax/print/attribute/standard/MediaSizeName|executive|42",
	"enum|javax/print/attribute/standard/MediaSizeName|ledger|43",
	"enum|javax/print/attribute/standard/MediaSizeName|tabloid|44",
	"enum|javax/print/attribute/standard/MediaSizeName|invoice|45",
	"enum|javax/print/attribute/standard/MediaSizeName|folio|46",
	"enum|javax/print/attribute/standard/MediaSizeName|quarto|47",
	"enum|javax/print/attribute/standard/MediaSizeName|japanese-postcard|48",
	"enum|javax/print/attribute/standard/MediaSizeName|japanese-double-postcard|49",
	"enum|javax/print/attribute/standard/MediaSizeName|a|50",
	"enum|javax/print/attribute/standard/MediaSizeName|b|51",
	"enum|javax/print/attribute/standard/MediaSizeName|c|52",
	"enum|javax/print/attribute/standard/MediaSizeName|d|53",
	"enum|javax/print/attribute/standard/MediaSizeName|e|54",
	"enum|javax/print/attribute/standard/MediaSizeName|iso-designated-long|55",
	"enum|javax/print/attribute/standard/MediaSizeName|italy-envelope|56",
	"enum|javax/print/attribute/standard/MediaSizeName|monarch-envelope|57",
	"enum|javax/print/attribute/standard/MediaSizeName|personal-envelope|58",
	"enum|javax/print/attribute/standard/MediaSizeName|na-number-9-envelope|59",
	"enum|javax/print/attribute/standard/MediaSizeName|na-number-10-envelope|60",
	"enum|javax/print/attribute/standard/MediaSizeName|na-number-11-envelope|61",
	"enum|javax/print/attribute/standard/MediaSizeName|na-number-12-envelope|62",
	"enum|javax/print/attribute/standard/MediaSizeName|na-number-14-envelope|63",
	"enum|javax/print/attribute/standard/MediaSizeName|na-6x9-envelope|64",
	"enum|javax/print/attribute/standard/MediaSizeName|na-7x9-envelope|65",
	"enum|javax/print/attribute/standard/MediaSizeName|na-9x11-envelope|66",
	"enum|javax/print/attribute/standard/MediaSizeName|na-9x12-envelope|67",
	"enum|javax/print/attribute/standard/MediaSizeName|na-10x13-envelope|68",
	"enum|javax/print/attribute/standard/MediaSizeName|na-10x14-envelope|69",
	"enum|javax/print/attribute/standard/MediaSizeName|na-10x15-envelope|70",
	"enum|javax/print/attribute/standard/MediaSizeName|na-5x7|71",
	"enum|javax/print/attribute/standard/MediaSizeName|na-8x10|72",
	"enum|javax/print/attribute/standard/MediaTray|top|0",
	"enum|javax/print/attribute/standard/MediaTray|middle|1",
	"enum|javax/print/attribute/standard/MediaTray|bottom|2",
	"enum|javax/print/attribute/standard/MediaTray|envelope|3",
	"enum|javax/print/attribute/standard/MediaTray|manual|4",
	"enum|javax/print/attribute/standard/MediaTray|large-capacity|5",
	"enum|javax/print/attribute/standard/MediaTray|main|6",
	"enum|javax/print/attribute/standard/MediaTray|side|7",
	"enum|javax/print/attribute/standard/PrinterStateReason|other|0",
	"enum|javax/print/attribute/standard/PrinterStateReason|media-needed|1",
	"enum|javax/print/attribute/standard/PrinterStateReason|media-jam|2",
	"enum|javax/print/attribute/standard/PrinterStateReason|paused|3",
	"enum|javax/print/attribute/standard/PrinterStateReason|toner-low|4",
	"enum|javax/print/attribute/standard/PrinterStateReason|toner-empty|5",
	"enum|javax/print/attribute/standard/PrinterStateReason|door-open|6",
	"enum|javax/print/attribute/standard/PrinterStateReason|media-empty|7",
	"enum|javax/print/attribute/standard/PrinterStateReason|interlock-open|8",
	"enum|javax/print/attribute/standard/PrinterStateReason|cover-open|9",
	"enum|javax/print/attribute/standard/JobStateReason|job-incoming|0",
	"enum|javax/print/attribute/standard/JobStateReason|job-outgoing|1",
	"enum|javax/print/attribute/standard/JobStateReason|job-queued|2",
	"enum|javax/print/attribute/standard/JobStateReason|job-printing|3",
	"enum|javax/print/attribute/standard/JobStateReason|job-completed-successfully|4",
	"enum|javax/print/attribute/standard/JobStateReason|job-canceled-by-user|5",
	"enum|javax/print/attribute/standard/JobStateReason|job-completed-with-errors|6",
	"mediasize|841000|1189000|iso-a0",
	"mediasize|594000|841000|iso-a1",
	"mediasize|420000|594000|iso-a2",
	"mediasize|297000|420000|iso-a3",
	"mediasize|210000|297000|iso-a4",
	"mediasize|148000|210000|iso-a5",
	"mediasize|105000|148000|iso-a6",
	"mediasize|74000|105000|iso-a7",
	"mediasize|52000|74000|iso-a8",
	"mediasize|37000|52000|iso-a9",
	"mediasize|26000|37000|iso-a10",
	"mediasize|1000000|1414000|iso-b0",
	"mediasize|707000|1000000|iso-b1",
	"mediasize|500000|707000|iso-b2",
	"mediasize|353000|500000|iso-b3",
	"mediasize|250000|353000|iso-b4",
	"mediasize|176000|250000|iso-b5",
	"mediasize|125000|176000|iso-b6",
	"mediasize|88000|125000|iso-b7",
	"mediasize|62000|88000|iso-b8",
	"mediasize|44000|62000|iso-b9",
	"mediasize|31000|44000|iso-b10",
	"mediasize|324000|458000|iso-c3",
	"mediasize|229000|324000|iso-c4",
	"mediasize|162000|229000|iso-c5",
	"mediasize|114000|162000|iso-c6",
	"mediasize|210000|330000|iso-designated-long",
	"mediasize|215900|279400|na-letter",
	"mediasize|215900|355600|na-legal",
	"mediasize|127000|177800|na-na-5x7",
	"mediasize|203200|254000|na-na-8x10",
	"mediasize|184100|266700|na-executive",
	"mediasize|279400|431800|na-ledger",
	"mediasize|279400|431800|na-tabloid",
	"mediasize|139700|215900|na-invoice",
	"mediasize|215900|330200|na-folio",
	"mediasize|215900|275000|na-quarto",
	"mediasize|1030000|1456000|jis-b0",
	"mediasize|728000|1030000|jis-b1",
	"mediasize|515000|728000|jis-b2",
	"mediasize|364000|515000|jis-b3",
	"mediasize|257000|364000|jis-b4",
	"mediasize|182000|257000|jis-b5",
	"mediasize|128000|182000|jis-b6",
	"mediasize|91000|128000|jis-b7",
	"mediasize|64000|91000|jis-b8",
	"mediasize|45000|64000|jis-b9",
	"mediasize|32000|45000|jis-b10",
	"mediasize|215900|279400|other-na-letter",
	"mediasize|215900|355600|other-na-legal",
	"mediasize|100000|148000|other-japanese-postcard",
	"mediasize|148000|200000|other-japanese-double-postcard",
	"encoding|PCM_SIGNED",
	"encoding|PCM_UNSIGNED",
	"encoding|PCM_FLOAT",
	"encoding|ULAW",
	"encoding|ALAW",
	"filetype|WAVE|wav|audio/x-wav",
	"filetype|AU|au|audio/basic",
	"filetype|AIFF|aiff|audio/x-aiff",
	"filetype|AIFC|aifc|audio/x-aiff",
	"filetype|SND|snd|audio/basic",
	"linetype|OPEN|Open",
	"linetype|CLOSE|Close",
	"linetype|START|Start",
	"linetype|STOP|Stop",
	"controltype|BooleanControl$Type|MUTE",
	"controltype|BooleanControl$Type|APPLY_REVERB",
	"controltype|FloatControl$Type|MASTER_GAIN",
	"controltype|FloatControl$Type|AUX_SEND",
	"controltype|FloatControl$Type|AUX_RETURN",
	"controltype|FloatControl$Type|REVERB_SEND",
	"controltype|FloatControl$Type|REVERB_RETURN",
	"controltype|FloatControl$Type|VOLUME",
	"controltype|FloatControl$Type|PAN",
	"controltype|FloatControl$Type|BALANCE",
	"controltype|FloatControl$Type|SAMPLE_RATE",
	"controltype|EnumControl$Type|REVERB",
	"syncmode|INTERNAL_CLOCK",
	"syncmode|MIDI_SYNC",
	"syncmode|MIDI_TIME_CODE",
	"syncmode|NO_SYNC",
};
static const char *ps_str_specs[] = {
	"UTF-8",
};
#endif
