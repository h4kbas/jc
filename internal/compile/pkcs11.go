package compile

import "fmt"

// Host-backed jdk.crypto.cryptoki PKCS#11 integration: SunPKCS11 provider
// configuration and the sun.security.pkcs11.wrapper surface (token, session,
// object/key, cipher, digest and signature calls) backed by runtime/jc_pkcs11.c.

var pkcs11Req []string

func init() {
	classes := map[string]builtinDef{
		"java/security/AuthProvider": {Name: "java/security/AuthProvider", Super: "java/security/Provider", Size: 16},

		"sun/security/pkcs11/SunPKCS11": {Name: "sun/security/pkcs11/SunPKCS11", Super: "java/security/AuthProvider", Size: 24,
			Fields: map[string]int{"p11stateJ": 16}},

		"sun/security/pkcs11/wrapper/PKCS11Exception": {Name: "sun/security/pkcs11/wrapper/PKCS11Exception", Super: "java/lang/Exception", Size: 56,
			Fields: map[string]int{"errorCodeJ": 40, "errorMsgLjava/lang/String;": 48}},
		"sun/security/pkcs11/wrapper/PKCS11$RV": {Name: "sun/security/pkcs11/wrapper/PKCS11$RV", Super: "java/lang/Object", Size: 16},
		"sun/security/pkcs11/wrapper/PKCS11": {Name: "sun/security/pkcs11/wrapper/PKCS11", Super: "java/lang/Object", Size: 16,
			Fields: map[string]int{"p11handleJ": 8}},
		"sun/security/pkcs11/wrapper/PKCS11Constants": {Name: "sun/security/pkcs11/wrapper/PKCS11Constants", Super: "java/lang/Object", IsIface: true, Size: 8},

		"sun/security/pkcs11/wrapper/CK_VERSION": {Name: "sun/security/pkcs11/wrapper/CK_VERSION", Super: "java/lang/Object", Size: 24,
			Fields: map[string]int{"majorB": 8, "minorB": 16}},
		"sun/security/pkcs11/wrapper/CK_INFO": {Name: "sun/security/pkcs11/wrapper/CK_INFO", Super: "java/lang/Object", Size: 48,
			Fields: map[string]int{"cryptokiVersionLsun/security/pkcs11/wrapper/CK_VERSION;": 8,
				"manufacturerID[C": 16, "flagsJ": 24,
				"libraryDescription[C": 32, "libraryVersionLsun/security/pkcs11/wrapper/CK_VERSION;": 40}},
		"sun/security/pkcs11/wrapper/CK_SLOT_INFO": {Name: "sun/security/pkcs11/wrapper/CK_SLOT_INFO", Super: "java/lang/Object", Size: 56,
			Fields: map[string]int{"slotDescription[C": 8, "manufacturerID[C": 16, "flagsJ": 24,
				"hardwareVersionLsun/security/pkcs11/wrapper/CK_VERSION;": 32,
				"firmwareVersionLsun/security/pkcs11/wrapper/CK_VERSION;": 40}},
		"sun/security/pkcs11/wrapper/CK_TOKEN_INFO": {Name: "sun/security/pkcs11/wrapper/CK_TOKEN_INFO", Super: "java/lang/Object", Size: 152,
			Fields: map[string]int{"label[C": 8, "manufacturerID[C": 16, "model[C": 24, "serialNumber[C": 32,
				"flagsJ": 40, "ulMaxSessionCountJ": 48, "ulSessionCountJ": 56,
				"ulMaxRwSessionCountJ": 64, "ulRwSessionCountJ": 72,
				"ulMaxPinLenJ": 80, "ulMinPinLenJ": 88,
				"ulTotalPublicMemoryJ": 96, "ulFreePublicMemoryJ": 104,
				"ulTotalPrivateMemoryJ": 112, "ulFreePrivateMemoryJ": 120,
				"hardwareVersionLsun/security/pkcs11/wrapper/CK_VERSION;": 128,
				"firmwareVersionLsun/security/pkcs11/wrapper/CK_VERSION;": 136, "utcTime[C": 144}},
		"sun/security/pkcs11/wrapper/CK_SESSION_INFO": {Name: "sun/security/pkcs11/wrapper/CK_SESSION_INFO", Super: "java/lang/Object", Size: 40,
			Fields: map[string]int{"slotIDJ": 8, "stateJ": 16, "flagsJ": 24, "ulDeviceErrorJ": 32}},
		"sun/security/pkcs11/wrapper/CK_MECHANISM_INFO": {Name: "sun/security/pkcs11/wrapper/CK_MECHANISM_INFO", Super: "java/lang/Object", Size: 56,
			Fields: map[string]int{"ulMinKeySizeJ": 8, "ulMaxKeySizeJ": 16, "flagsJ": 24,
				"iMinKeySizeI": 32, "iMaxKeySizeI": 40}},
		"sun/security/pkcs11/wrapper/CK_MECHANISM": {Name: "sun/security/pkcs11/wrapper/CK_MECHANISM", Super: "java/lang/Object", Size: 24,
			Fields: map[string]int{"mechanismJ": 8, "pParameterLjava/lang/Object;": 16}},
		"sun/security/pkcs11/wrapper/CK_ATTRIBUTE": {Name: "sun/security/pkcs11/wrapper/CK_ATTRIBUTE", Super: "java/lang/Object", Size: 24,
			Fields: map[string]int{"typeJ": 8, "pValueLjava/lang/Object;": 16}},
		"sun/security/pkcs11/wrapper/CK_C_INITIALIZE_ARGS": {Name: "sun/security/pkcs11/wrapper/CK_C_INITIALIZE_ARGS", Super: "java/lang/Object", Size: 56,
			Fields: map[string]int{
				"CreateMutexLsun/security/pkcs11/wrapper/CK_CREATEMUTEX;":   8,
				"DestroyMutexLsun/security/pkcs11/wrapper/CK_DESTROYMUTEX;": 16,
				"LockMutexLsun/security/pkcs11/wrapper/CK_LOCKMUTEX;":       24,
				"UnlockMutexLsun/security/pkcs11/wrapper/CK_UNLOCKMUTEX;":   32,
				"flagsJ": 40, "pReservedLjava/lang/Object;": 48}},

		"sun/security/pkcs11/wrapper/CK_CREATEMUTEX": {Name: "sun/security/pkcs11/wrapper/CK_CREATEMUTEX", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"CreateMutex", "([Ljava/lang/Object;)J"}}},
		"sun/security/pkcs11/wrapper/CK_DESTROYMUTEX": {Name: "sun/security/pkcs11/wrapper/CK_DESTROYMUTEX", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"DestroyMutex", "(J)V"}}},
		"sun/security/pkcs11/wrapper/CK_LOCKMUTEX": {Name: "sun/security/pkcs11/wrapper/CK_LOCKMUTEX", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"LockMutex", "(J)V"}}},
		"sun/security/pkcs11/wrapper/CK_UNLOCKMUTEX": {Name: "sun/security/pkcs11/wrapper/CK_UNLOCKMUTEX", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"UnlockMutex", "(J)V"}}},
		"sun/security/pkcs11/wrapper/CK_NOTIFY": {Name: "sun/security/pkcs11/wrapper/CK_NOTIFY", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"CK_NOTIFY", "(JJLjava/lang/Object;)V"}}},
	}
	for name, def := range classes {
		builtinDefs[name] = def
	}
	builtinIfaces["sun/security/pkcs11/wrapper/PKCS11Exception"] = nil

	// Mechanisms and object/attribute constants exposed by PKCS11/Consts.
	consts := map[string]int64{
		"CKF_RW_SESSION": 0x2, "CKF_SERIAL_SESSION": 0x4,
		"CKF_TOKEN_PRESENT": 0x1, "CKF_REMOVABLE_DEVICE": 0x2, "CKF_HW_SLOT": 0x4,
		"CKF_ENCRYPT": 0x100, "CKF_DECRYPT": 0x200, "CKF_DIGEST": 0x400,
		"CKF_SIGN": 0x800, "CKF_SIGN_RECOVER": 0x1000, "CKF_VERIFY": 0x2000,
		"CKF_VERIFY_RECOVER": 0x4000, "CKF_GENERATE": 0x8000, "CKF_GENERATE_KEY_PAIR": 0x10000,
		"CKF_WRAP": 0x20000, "CKF_UNWRAP": 0x40000, "CKF_DERIVE": 0x80000,
		"CKA_CLASS": 0x0, "CKA_TOKEN": 0x1, "CKA_PRIVATE": 0x2, "CKA_LABEL": 0x3,
		"CKA_APPLICATION": 0x10, "CKA_VALUE": 0x11, "CKA_OBJECT_ID": 0x12,
		"CKA_KEY_TYPE": 0x100, "CKA_ID": 0x102, "CKA_SENSITIVE": 0x103,
		"CKA_ENCRYPT": 0x104, "CKA_DECRYPT": 0x105, "CKA_WRAP": 0x106,
		"CKA_UNWRAP": 0x107, "CKA_SIGN": 0x108, "CKA_SIGN_RECOVER": 0x109,
		"CKA_VERIFY": 0x10a, "CKA_VERIFY_RECOVER": 0x10b, "CKA_DERIVE": 0x10c,
		"CKA_MODULUS": 0x120, "CKA_MODULUS_BITS": 0x121, "CKA_PUBLIC_EXPONENT": 0x122,
		"CKA_PRIVATE_EXPONENT": 0x123, "CKA_PRIME_1": 0x124, "CKA_PRIME_2": 0x125,
		"CKA_EXPONENT_1": 0x126, "CKA_EXPONENT_2": 0x127, "CKA_COEFFICIENT": 0x128,
		"CKA_VALUE_LEN": 0x161, "CKA_EC_PARAMS": 0x180, "CKA_EC_POINT": 0x181,
		"CKO_DATA": 0x0, "CKO_CERTIFICATE": 0x1, "CKO_PUBLIC_KEY": 0x2,
		"CKO_PRIVATE_KEY": 0x3, "CKO_SECRET_KEY": 0x4,
		"CKK_RSA": 0x0, "CKK_DSA": 0x1, "CKK_EC": 0x3, "CKK_ECDSA": 0x3,
		"CKK_GENERIC_SECRET": 0x10, "CKK_AES": 0x1f,
		"CKU_SO": 0x0, "CKU_USER": 0x1, "CKU_CONTEXT_SPECIFIC": 0x2,
		"CKM_RSA_PKCS_KEY_PAIR_GEN": 0x0, "CKM_RSA_PKCS": 0x1, "CKM_RSA_PKCS_OAEP": 0x9,
		"CKM_RSA_PKCS_PSS": 0xd, "CKM_SHA1_RSA_PKCS": 0x6,
		"CKM_SHA256_RSA_PKCS": 0x40, "CKM_SHA384_RSA_PKCS": 0x41, "CKM_SHA512_RSA_PKCS": 0x42,
		"CKM_SHA256_RSA_PKCS_PSS": 0x43, "CKM_MD5": 0x210, "CKM_SHA_1": 0x220,
		"CKM_SHA256": 0x250, "CKM_SHA384": 0x260, "CKM_SHA512": 0x270,
		"CKM_SHA224": 0x255, "CKM_MD5_HMAC": 0x211, "CKM_SHA_1_HMAC": 0x221,
		"CKM_SHA256_HMAC": 0x251, "CKM_SHA384_HMAC": 0x261, "CKM_SHA512_HMAC": 0x271,
		"CKM_GENERIC_SECRET_KEY_GEN": 0x350,
		"CKM_EC_KEY_PAIR_GEN":        0x1040, "CKM_ECDSA": 0x1041, "CKM_ECDSA_SHA1": 0x1042,
		"CKM_ECDSA_SHA224": 0x1043, "CKM_ECDSA_SHA256": 0x1044,
		"CKM_ECDSA_SHA384": 0x1045, "CKM_ECDSA_SHA512": 0x1046,
		"CKM_ECDH1_DERIVE": 0x1050, "CKM_AES_KEY_GEN": 0x1080,
		"CKM_AES_ECB": 0x1081, "CKM_AES_CBC": 0x1082, "CKM_AES_CBC_PAD": 0x1085,
		"CKM_AES_CTR": 0x1086, "CKM_AES_GCM": 0x1087,
		"CKR_OK": 0x0, "CKR_CANCEL": 0x1, "CKR_HOST_MEMORY": 0x2,
		"CKR_SLOT_ID_INVALID": 0x3, "CKR_GENERAL_ERROR": 0x5,
		"CKR_ARGUMENTS_BAD": 0x7, "CKR_ATTRIBUTE_READ_ONLY": 0x10,
		"CKR_ATTRIBUTE_SENSITIVE": 0x11, "CKR_ATTRIBUTE_TYPE_INVALID": 0x12,
		"CKR_ATTRIBUTE_VALUE_INVALID": 0x13, "CKR_DEVICE_ERROR": 0x30,
		"CKR_FUNCTION_NOT_SUPPORTED": 0x54, "CKR_MECHANISM_INVALID": 0x70,
		"CKR_OBJECT_HANDLE_INVALID": 0x82, "CKR_PIN_INCORRECT": 0xa0,
		"CKR_SESSION_HANDLE_INVALID": 0xb3, "CKR_TOKEN_NOT_PRESENT": 0xe0,
		"CKR_USER_NOT_LOGGED_IN": 0x101, "CKR_BUFFER_TOO_SMALL": 0x150,
		"CKR_CRYPTOKI_NOT_INITIALIZED": 0x190,
	}
	for name, v := range consts {
		kind := fmt.Sprintf("lit_%d", v)
		staticKinds["sun/security/pkcs11/wrapper/PKCS11."+name] = kind
		staticKinds["sun/security/pkcs11/wrapper/PKCS11Constants."+name] = kind
	}
	staticKinds["sun/security/pkcs11/wrapper/PKCS11Constants.TRUE"] = "bool_true"
	staticKinds["sun/security/pkcs11/wrapper/PKCS11Constants.FALSE"] = "bool_false"
	staticKinds["sun/security/pkcs11/wrapper/PKCS11Constants.CK_UNAVAILABLE_INFORMATION"] = "lit_-1"
	staticKinds["sun/security/pkcs11/wrapper/PKCS11Constants.CK_EFFECTIVELY_INFINITE"] = "lit_0"
	staticKinds["sun/security/pkcs11/wrapper/PKCS11Constants.CK_INVALID_HANDLE"] = "lit_0"

	pkcs11Req = append([]string{}, cryptoReq...)
	pkcs11Req = append(pkcs11Req,
		"java/security/AuthProvider", "sun/security/pkcs11/SunPKCS11",
		"sun/security/pkcs11/wrapper/PKCS11", "sun/security/pkcs11/wrapper/PKCS11Constants", "sun/security/pkcs11/wrapper/PKCS11Exception",
		"sun/security/pkcs11/wrapper/PKCS11$RV",
		"sun/security/pkcs11/wrapper/CK_VERSION", "sun/security/pkcs11/wrapper/CK_INFO",
		"sun/security/pkcs11/wrapper/CK_SLOT_INFO", "sun/security/pkcs11/wrapper/CK_TOKEN_INFO",
		"sun/security/pkcs11/wrapper/CK_SESSION_INFO", "sun/security/pkcs11/wrapper/CK_MECHANISM_INFO",
		"sun/security/pkcs11/wrapper/CK_MECHANISM", "sun/security/pkcs11/wrapper/CK_ATTRIBUTE",
		"sun/security/pkcs11/wrapper/CK_C_INITIALIZE_ARGS", "sun/security/pkcs11/wrapper/CK_NOTIFY",
		"sun/security/pkcs11/wrapper/CK_CREATEMUTEX", "sun/security/pkcs11/wrapper/CK_DESTROYMUTEX",
		"sun/security/pkcs11/wrapper/CK_LOCKMUTEX", "sun/security/pkcs11/wrapper/CK_UNLOCKMUTEX",
		"java/security/InvalidParameterException", "javax/security/auth/login/LoginException",
		"javax/security/auth/Subject", "javax/security/auth/callback/CallbackHandler",
		"java/io/IOException", "java/lang/Long", "java/lang/Boolean", "java/lang/Integer", "java/lang/Object", "[J", "[B", "[C",
		"[Lsun/security/pkcs11/wrapper/CK_ATTRIBUTE;", "sun/security/pkcs11/wrapper/CK_MECHANISM",
	)

	add := func(owner, name, desc string, in *Intrinsic) {
		if in.Instance && len(in.Params) > 0 {
			in.Recv = true
		}
		if in.Requires == nil {
			in.Requires = pkcs11Req
		}
		intrinsics[intKey(owner, name, desc)] = in
	}
	stat := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: params})
	}
	inst := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: append([]string{"i64"}, params...), Instance: true})
	}

	// Provider / AuthProvider / SunPKCS11
	add("java/security/AuthProvider", "<init>", "(Ljava/lang/String;DLjava/lang/String;)V",
		&Intrinsic{Sym: "jc_provider_init_obj", Ret: "void", Params: []string{"i64", "i64", "i64", "i64"}, Instance: true})
	add("java/security/AuthProvider", "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V",
		&Intrinsic{Sym: "jc_provider_init_obj_str", Ret: "void", Params: []string{"i64", "i64", "i64", "i64"}, Instance: true})
	inst("java/security/AuthProvider", "login", "(Ljavax/security/auth/Subject;Ljavax/security/auth/callback/CallbackHandler;)V", "jc_p11_provider_login", "void", "i64", "i64")
	inst("java/security/AuthProvider", "logout", "()V", "jc_p11_provider_logout", "void")
	inst("java/security/AuthProvider", "setCallbackHandler", "(Ljavax/security/auth/callback/CallbackHandler;)V", "jc_p11_provider_setCallbackHandler", "void", "i64")

	inst("sun/security/pkcs11/SunPKCS11", "<init>", "()V", "jc_p11_sunpkcs11_init", "void")
	inst("sun/security/pkcs11/SunPKCS11", "configure", "(Ljava/lang/String;)Ljava/security/Provider;", "jc_p11_sunpkcs11_configure", "i64", "i64")
	inst("sun/security/pkcs11/SunPKCS11", "isConfigured", "()Z", "jc_p11_sunpkcs11_isConfigured", "i32")
	inst("sun/security/pkcs11/SunPKCS11", "login", "(Ljavax/security/auth/Subject;Ljavax/security/auth/callback/CallbackHandler;)V", "jc_p11_provider_login", "void", "i64", "i64")
	inst("sun/security/pkcs11/SunPKCS11", "logout", "()V", "jc_p11_provider_logout", "void")
	inst("sun/security/pkcs11/SunPKCS11", "setCallbackHandler", "(Ljavax/security/auth/callback/CallbackHandler;)V", "jc_p11_provider_setCallbackHandler", "void", "i64")
	inst("sun/security/pkcs11/SunPKCS11", "equals", "(Ljava/lang/Object;)Z", "jc_provider_equals", "i32", "i64")
	inst("sun/security/pkcs11/SunPKCS11", "hashCode", "()I", "jc_provider_hashCode", "i32")

	// Wrapper value types
	inst("sun/security/pkcs11/wrapper/PKCS11Exception", "<init>", "(JLjava/lang/String;)V", "jc_p11_exc_init", "void", "i64", "i64")
	inst("sun/security/pkcs11/wrapper/PKCS11Exception", "getErrorCode", "()J", "jc_p11_exc_getErrorCode", "i64")
	inst("sun/security/pkcs11/wrapper/PKCS11Exception", "getMessage", "()Ljava/lang/String;", "jc_p11_exc_getMessage", "i64")
	inst("sun/security/pkcs11/wrapper/PKCS11Exception", "match", "(Lsun/security/pkcs11/wrapper/PKCS11Exception$RV;)Z", "jc_p11_exc_match", "i32", "i64")

	inst("sun/security/pkcs11/wrapper/CK_VERSION", "<init>", "(II)V", "jc_p11_version_init", "void", "i32", "i32")
	inst("sun/security/pkcs11/wrapper/CK_VERSION", "toString", "()Ljava/lang/String;", "jc_p11_version_toString", "i64")
	inst("sun/security/pkcs11/wrapper/CK_MECHANISM", "<init>", "(J)V", "jc_p11_mech_init1", "void", "i64")
	inst("sun/security/pkcs11/wrapper/CK_MECHANISM", "<init>", "(J[B)V", "jc_p11_mech_init2", "void", "i64", "i64")
	inst("sun/security/pkcs11/wrapper/CK_ATTRIBUTE", "<init>", "()V", "jc_p11_attr_init", "void")
	inst("sun/security/pkcs11/wrapper/CK_ATTRIBUTE", "<init>", "(J)V", "jc_p11_attr_init_type", "void", "i64")
	inst("sun/security/pkcs11/wrapper/CK_ATTRIBUTE", "<init>", "(JLjava/lang/Object;)V", "jc_p11_attr_init_obj", "void", "i64", "i64")
	inst("sun/security/pkcs11/wrapper/CK_ATTRIBUTE", "<init>", "(JZ)V", "jc_p11_attr_init_bool", "void", "i64", "i32")
	inst("sun/security/pkcs11/wrapper/CK_ATTRIBUTE", "<init>", "(JJ)V", "jc_p11_attr_init_long", "void", "i64", "i64")
	inst("sun/security/pkcs11/wrapper/CK_ATTRIBUTE", "getByteArray", "()[B", "jc_p11_attr_getByteArray", "i64")
	inst("sun/security/pkcs11/wrapper/CK_ATTRIBUTE", "getLong", "()J", "jc_p11_attr_getLong", "i64")
	inst("sun/security/pkcs11/wrapper/CK_ATTRIBUTE", "getBoolean", "()Z", "jc_p11_attr_getBoolean", "i32")
	inst("sun/security/pkcs11/wrapper/CK_C_INITIALIZE_ARGS", "<init>", "()V", "jc_p11_cinit_init", "void")

	// Wrapper PKCS11 surface
	stat("sun/security/pkcs11/wrapper/PKCS11", "loadNative", "()V", "jc_p11_noop", "void")
	stat("sun/security/pkcs11/wrapper/PKCS11", "getInstance", "(Ljava/lang/String;Ljava/lang/String;Lsun/security/pkcs11/wrapper/CK_C_INITIALIZE_ARGS;Z)Lsun/security/pkcs11/wrapper/PKCS11;", "jc_p11_getInstance", "i64", "i64", "i64", "i64", "i32")
	stat("sun/security/pkcs11/wrapper/PKCS11", "freeMechanism", "(J)J", "jc_p11_freeMechanism", "i64", "i64")
	inst("sun/security/pkcs11/wrapper/PKCS11", "<init>", "(Ljava/lang/String;Ljava/lang/String;)V", "jc_p11_module_init", "void", "i64", "i64")
	inst("sun/security/pkcs11/wrapper/PKCS11", "getVersion", "()Lsun/security/pkcs11/wrapper/CK_VERSION;", "jc_p11_getVersion", "i64")
	inst("sun/security/pkcs11/wrapper/PKCS11", "C_GetInfo", "()Lsun/security/pkcs11/wrapper/CK_INFO;", "jc_p11_C_GetInfo", "i64")
	inst("sun/security/pkcs11/wrapper/PKCS11", "C_GetSlotList", "(Z)[J", "jc_p11_C_GetSlotList", "i64", "i32")
	inst("sun/security/pkcs11/wrapper/PKCS11", "C_GetSlotInfo", "(J)Lsun/security/pkcs11/wrapper/CK_SLOT_INFO;", "jc_p11_C_GetSlotInfo", "i64", "i64")
	inst("sun/security/pkcs11/wrapper/PKCS11", "C_GetTokenInfo", "(J)Lsun/security/pkcs11/wrapper/CK_TOKEN_INFO;", "jc_p11_C_GetTokenInfo", "i64", "i64")
	inst("sun/security/pkcs11/wrapper/PKCS11", "C_GetMechanismList", "(J)[J", "jc_p11_C_GetMechanismList", "i64", "i64")
	inst("sun/security/pkcs11/wrapper/PKCS11", "C_GetMechanismInfo", "(JJ)Lsun/security/pkcs11/wrapper/CK_MECHANISM_INFO;", "jc_p11_C_GetMechanismInfo", "i64", "i64", "i64")
	inst("sun/security/pkcs11/wrapper/PKCS11", "C_OpenSession", "(JJLjava/lang/Object;Lsun/security/pkcs11/wrapper/CK_NOTIFY;)J", "jc_p11_C_OpenSession", "i64", "i64", "i64", "i64", "i64")
	inst("sun/security/pkcs11/wrapper/PKCS11", "C_CloseSession", "(J)V", "jc_p11_C_CloseSession", "void", "i64")
	inst("sun/security/pkcs11/wrapper/PKCS11", "C_GetSessionInfo", "(J)Lsun/security/pkcs11/wrapper/CK_SESSION_INFO;", "jc_p11_C_GetSessionInfo", "i64", "i64")
	inst("sun/security/pkcs11/wrapper/PKCS11", "C_Login", "(JJ[C)V", "jc_p11_C_Login", "void", "i64", "i64", "i64")
	inst("sun/security/pkcs11/wrapper/PKCS11", "C_Logout", "(J)V", "jc_p11_C_Logout", "void", "i64")
	inst("sun/security/pkcs11/wrapper/PKCS11", "C_CreateObject", "(J[Lsun/security/pkcs11/wrapper/CK_ATTRIBUTE;)J", "jc_p11_C_CreateObject", "i64", "i64", "i64")
	inst("sun/security/pkcs11/wrapper/PKCS11", "C_DestroyObject", "(JJ)V", "jc_p11_C_DestroyObject", "void", "i64", "i64")
	inst("sun/security/pkcs11/wrapper/PKCS11", "C_GetAttributeValue", "(JJ[Lsun/security/pkcs11/wrapper/CK_ATTRIBUTE;)V", "jc_p11_C_GetAttributeValue", "void", "i64", "i64", "i64")
	inst("sun/security/pkcs11/wrapper/PKCS11", "C_FindObjectsInit", "(J[Lsun/security/pkcs11/wrapper/CK_ATTRIBUTE;)V", "jc_p11_C_FindObjectsInit", "void", "i64", "i64")
	inst("sun/security/pkcs11/wrapper/PKCS11", "C_FindObjects", "(JJ)[J", "jc_p11_C_FindObjects", "i64", "i64", "i64")
	inst("sun/security/pkcs11/wrapper/PKCS11", "C_FindObjectsFinal", "(J)V", "jc_p11_C_FindObjectsFinal", "void", "i64")
	inst("sun/security/pkcs11/wrapper/PKCS11", "C_EncryptInit", "(JLsun/security/pkcs11/wrapper/CK_MECHANISM;J)V", "jc_p11_C_EncryptInit", "void", "i64", "i64", "i64")
	inst("sun/security/pkcs11/wrapper/PKCS11", "C_DecryptInit", "(JLsun/security/pkcs11/wrapper/CK_MECHANISM;J)V", "jc_p11_C_DecryptInit", "void", "i64", "i64", "i64")
	inst("sun/security/pkcs11/wrapper/PKCS11", "C_Encrypt", "(JJ[BIIJ[BII)I", "jc_p11_C_Encrypt", "i32", "i64", "i64", "i64", "i32", "i32", "i64", "i64", "i32", "i32")
	inst("sun/security/pkcs11/wrapper/PKCS11", "C_EncryptUpdate", "(JJ[BIIJ[BII)I", "jc_p11_C_EncryptUpdate", "i32", "i64", "i64", "i64", "i32", "i32", "i64", "i64", "i32", "i32")
	inst("sun/security/pkcs11/wrapper/PKCS11", "C_EncryptFinal", "(JJ[BII)I", "jc_p11_C_EncryptFinal", "i32", "i64", "i64", "i64", "i32", "i32")
	inst("sun/security/pkcs11/wrapper/PKCS11", "C_Decrypt", "(JJ[BIIJ[BII)I", "jc_p11_C_Decrypt", "i32", "i64", "i64", "i64", "i32", "i32", "i64", "i64", "i32", "i32")
	inst("sun/security/pkcs11/wrapper/PKCS11", "C_DecryptUpdate", "(JJ[BIIJ[BII)I", "jc_p11_C_DecryptUpdate", "i32", "i64", "i64", "i64", "i32", "i32", "i64", "i64", "i32", "i32")
	inst("sun/security/pkcs11/wrapper/PKCS11", "C_DecryptFinal", "(JJ[BII)I", "jc_p11_C_DecryptFinal", "i32", "i64", "i64", "i64", "i32", "i32")
	inst("sun/security/pkcs11/wrapper/PKCS11", "C_DigestInit", "(JLsun/security/pkcs11/wrapper/CK_MECHANISM;)V", "jc_p11_C_DigestInit", "void", "i64", "i64")
	inst("sun/security/pkcs11/wrapper/PKCS11", "C_DigestSingle", "(JLsun/security/pkcs11/wrapper/CK_MECHANISM;[BII[BII)I", "jc_p11_C_DigestSingle", "i32", "i64", "i64", "i64", "i32", "i32", "i64", "i32", "i32")
	inst("sun/security/pkcs11/wrapper/PKCS11", "C_DigestUpdate", "(JJ[BII)V", "jc_p11_C_DigestUpdate", "void", "i64", "i64", "i64", "i32", "i32")
	inst("sun/security/pkcs11/wrapper/PKCS11", "C_DigestFinal", "(J[BII)I", "jc_p11_C_DigestFinal", "i32", "i64", "i32", "i32")
	inst("sun/security/pkcs11/wrapper/PKCS11", "C_SignInit", "(JLsun/security/pkcs11/wrapper/CK_MECHANISM;J)V", "jc_p11_C_SignInit", "void", "i64", "i64", "i64")
	inst("sun/security/pkcs11/wrapper/PKCS11", "C_Sign", "(J[B)[B", "jc_p11_C_Sign", "i64", "i64")
	inst("sun/security/pkcs11/wrapper/PKCS11", "C_SignUpdate", "(JJ[BII)V", "jc_p11_C_SignUpdate", "void", "i64", "i64", "i64", "i32", "i32")
	inst("sun/security/pkcs11/wrapper/PKCS11", "C_SignFinal", "(JI)[B", "jc_p11_C_SignFinal", "i64", "i32")
	inst("sun/security/pkcs11/wrapper/PKCS11", "C_VerifyInit", "(JLsun/security/pkcs11/wrapper/CK_MECHANISM;J)V", "jc_p11_C_VerifyInit", "void", "i64", "i64", "i64")
	inst("sun/security/pkcs11/wrapper/PKCS11", "C_Verify", "(J[B[B)V", "jc_p11_C_Verify", "void", "i64", "i64")
	inst("sun/security/pkcs11/wrapper/PKCS11", "C_VerifyUpdate", "(JJ[BII)V", "jc_p11_C_VerifyUpdate", "void", "i64", "i64", "i64", "i32", "i32")
	inst("sun/security/pkcs11/wrapper/PKCS11", "C_VerifyFinal", "(J[B)V", "jc_p11_C_VerifyFinal", "void", "i64")
	inst("sun/security/pkcs11/wrapper/PKCS11", "C_GenerateKey", "(JLsun/security/pkcs11/wrapper/CK_MECHANISM;[Lsun/security/pkcs11/wrapper/CK_ATTRIBUTE;)J", "jc_p11_C_GenerateKey", "i64", "i64", "i64")
	inst("sun/security/pkcs11/wrapper/PKCS11", "C_GenerateKeyPair", "(JLsun/security/pkcs11/wrapper/CK_MECHANISM;[Lsun/security/pkcs11/wrapper/CK_ATTRIBUTE;[Lsun/security/pkcs11/wrapper/CK_ATTRIBUTE;)[J", "jc_p11_C_GenerateKeyPair", "i64", "i64", "i64", "i64")
	inst("sun/security/pkcs11/wrapper/PKCS11", "C_GenerateRandom", "(J[B)V", "jc_p11_C_GenerateRandom", "void", "i64")
	inst("sun/security/pkcs11/wrapper/PKCS11", "C_Finalize", "(Ljava/lang/Object;)V", "jc_p11_C_Finalize", "void", "i64")

}
