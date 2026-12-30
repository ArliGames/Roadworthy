#include "Settings.h"

#include "Platform.h"
#include "RiderPose.h"
#include "TyreWear.h"

#include <filesystem>
#include <sstream>

namespace
{
	std::string FormatFloat(float a_v)
	{
		return std::format("{}", a_v);
	}

	float ReadFloat(const std::string& a_file, const char* a_sec, const char* a_key, float a_def)
	{
		if (!Platform::IniHasKey(a_file, a_sec, a_key)) {
			Platform::IniWrite(a_file, a_sec, a_key, FormatFloat(a_def));
			return a_def;
		}
		const auto s = Platform::IniRead(a_file, a_sec, a_key, FormatFloat(a_def));
		try {
			return std::stof(s);
		} catch (...) {
			REX::WARN("ini [{}] {}='{}' is not a number, using {}", a_sec, a_key, s, a_def);
			return a_def;
		}
	}

	int ReadInt(const std::string& a_file, const char* a_sec, const char* a_key, int a_def)
	{
		if (!Platform::IniHasKey(a_file, a_sec, a_key)) {
			Platform::IniWrite(a_file, a_sec, a_key, std::to_string(a_def));
			return a_def;
		}
		const auto s = Platform::IniRead(a_file, a_sec, a_key, std::to_string(a_def));
		try {
			return std::stoi(s, nullptr, 0);
		} catch (...) {
			REX::WARN("ini [{}] {}='{}' is not an integer, using {}", a_sec, a_key, s, a_def);
			return a_def;
		}
	}

	std::string ReadString(const std::string& a_file, const char* a_sec, const char* a_key, const std::string& a_def)
	{
		if (!Platform::IniHasKey(a_file, a_sec, a_key)) {
			Platform::IniWrite(a_file, a_sec, a_key, a_def);
			return a_def;
		}
		return Platform::IniRead(a_file, a_sec, a_key, a_def);
	}

	std::array<float, 3> ReadVec3(const std::string& a_file, const char* a_sec, const char* a_key, const std::array<float, 3>& a_def)
	{
		const auto def = std::format("{}, {}, {}", a_def[0], a_def[1], a_def[2]);
		const auto s = ReadString(a_file, a_sec, a_key, def);
		std::array<float, 3> v{};
		if (sscanf_s(s.c_str(), "%f , %f , %f", &v[0], &v[1], &v[2]) != 3) {
			REX::WARN("ini [{}] {}='{}' is not 'x, y, z', using {}", a_sec, a_key, s, def);
			return a_def;
		}
		return v;
	}

	std::uint32_t ReadHex(const std::string& a_file, const char* a_sec, const char* a_key, std::uint32_t a_def)
	{
		const auto def = std::format("0x{:08X}", a_def);
		if (!Platform::IniHasKey(a_file, a_sec, a_key)) {
			Platform::IniWrite(a_file, a_sec, a_key, def);
			return a_def;
		}
		const auto s = Platform::IniRead(a_file, a_sec, a_key, def);
		try {
			return static_cast<std::uint32_t>(std::stoul(s, nullptr, 16));
		} catch (...) {
			REX::WARN("ini [{}] {}='{}' is not a hex form ID, using {}", a_sec, a_key, s, def);
			return a_def;
		}
	}
}

Settings& GetSettings()
{
	static Settings s;
	return s;
}

std::string Settings::Path() const
{
	return Platform::PluginDirectory() + "Roadworthy.ini";
}

void Settings::Load()
{
	const Settings d{};  // defaults
	const auto     f = Path();

	// the physics tuning changed completely in version 3: keep the old file as a backup, start fresh
	if (std::filesystem::exists(f)) {
		const int ver = std::atoi(Platform::IniRead(f, "Meta", "Version", "0").c_str());
		if (ver < kVersion) {
			const auto bak = f + std::format(".v{}.bak", ver);
			std::error_code ec;
			std::filesystem::rename(f, bak, ec);
			REX::INFO("ini version {} is older than {}: moved to {} {}", ver, kVersion, bak, ec ? "(failed: " + ec.message() + ")" : "");
		}
	}
	Platform::IniWrite(f, "Meta", "Version", std::to_string(kVersion));

	crateFormID = ReadHex(f, "Vehicle", "CrateFormID", d.crateFormID);
	mass = ReadFloat(f, "Vehicle", "MassKg", d.mass);
	length = ReadFloat(f, "Vehicle", "LengthM", d.length);
	width = ReadFloat(f, "Vehicle", "WidthM", d.width);
	height = ReadFloat(f, "Vehicle", "HeightM", d.height);
	gravity = ReadFloat(f, "Vehicle", "Gravity", d.gravity);
	linearDamping = ReadFloat(f, "Vehicle", "LinearDamping", d.linearDamping);
	angularDamping = ReadFloat(f, "Vehicle", "AngularDamping", d.angularDamping);
	dragCoeff = ReadFloat(f, "Vehicle", "DragCoeff", d.dragCoeff);
	visualOffsetZ = ReadFloat(f, "Vehicle", "VisualOffsetZ", d.visualOffsetZ);
	modelYawDeg = ReadFloat(f, "Vehicle", "ModelYawDeg", d.modelYawDeg);
	spawnDistance = ReadFloat(f, "Vehicle", "SpawnDistanceM", d.spawnDistance);
	useSplitMesh = ReadInt(f, "Vehicle", "UseSplitMesh", d.useSplitMesh ? 1 : 0) != 0;
	splitPlugin = ReadString(f, "Vehicle", "SplitPlugin", d.splitPlugin);
	splitFormID = ReadHex(f, "Vehicle", "SplitFormID", d.splitFormID);
	keyframedBody = ReadInt(f, "Vehicle", "KeyframedBody", d.keyframedBody ? 1 : 0) != 0;

	animateParts = ReadInt(f, "Wheels", "AnimateParts", d.animateParts ? 1 : 0) != 0;
	visualWheelRadius = ReadFloat(f, "Wheels", "WheelRadiusM", d.visualWheelRadius);
	spinSign = ReadFloat(f, "Wheels", "SpinSign", d.spinSign);
	steerVisualScale = ReadFloat(f, "Wheels", "SteerVisualScale", d.steerVisualScale);
	steerVisualMaxDeg = ReadFloat(f, "Wheels", "SteerVisualMaxDeg", d.steerVisualMaxDeg);
	forkRakeDeg = ReadFloat(f, "Wheels", "ForkRakeDeg", d.forkRakeDeg);
	suspensionVisual = ReadInt(f, "Wheels", "SuspensionVisual", d.suspensionVisual ? 1 : 0) != 0;
	frontTravelUpM = ReadFloat(f, "Wheels", "FrontTravelUpM", d.frontTravelUpM);
	frontTravelDownM = ReadFloat(f, "Wheels", "FrontTravelDownM", d.frontTravelDownM);
	rearTravelM = ReadFloat(f, "Wheels", "RearTravelM", d.rearTravelM);
	suspensionVisualRate = ReadFloat(f, "Wheels", "SuspensionVisualRate", d.suspensionVisualRate);
	modelAxleZ = ReadFloat(f, "Wheels", "ModelAxleZM", d.modelAxleZ);

	wheels = ReadInt(f, "Suspension", "Wheels", d.wheels);
	frontWheelY = ReadFloat(f, "Suspension", "FrontWheelYM", d.frontWheelY);
	rearWheelY = ReadFloat(f, "Suspension", "RearWheelYM", d.rearWheelY);
	wheelbase = ReadFloat(f, "Suspension", "WheelbaseM", d.wheelbase);
	track = ReadFloat(f, "Suspension", "TrackM", d.track);
	restLength = ReadFloat(f, "Suspension", "RestLengthM", d.restLength);
	wheelRadius = ReadFloat(f, "Suspension", "WheelRadiusM", d.wheelRadius);
	rayStartAbove = ReadFloat(f, "Suspension", "RayStartAboveM", d.rayStartAbove);
	springK = ReadFloat(f, "Suspension", "SpringK", d.springK);
	damperC = ReadFloat(f, "Suspension", "DamperC", d.damperC);
	probeExtra = ReadFloat(f, "Suspension", "ProbeExtraM", d.probeExtra);
	floorClearance = ReadFloat(f, "Suspension", "FloorClearanceM", d.floorClearance);
	stepMax = ReadFloat(f, "Suspension", "StepMaxM", d.stepMax);
	stepLiftRate = ReadFloat(f, "Suspension", "StepLiftRate", d.stepLiftRate);

	corneringStiffness = ReadFloat(f, "Tyres", "CorneringStiffness", d.corneringStiffness);
	mu = ReadFloat(f, "Tyres", "Mu", d.mu);
	maxDriveForce = ReadFloat(f, "Tyres", "MaxDriveForce", d.maxDriveForce);
	reverseForce = ReadFloat(f, "Tyres", "ReverseForce", d.reverseForce);
	brakeForce = ReadFloat(f, "Tyres", "BrakeForce", d.brakeForce);
	rollingResistance = ReadFloat(f, "Tyres", "RollingResistance", d.rollingResistance);
	engineBrakeForce = ReadFloat(f, "Tyres", "EngineBraking", d.engineBrakeForce);  // build 119 (new keys are added with their defaults)
	engineBrakeTopShare = ReadFloat(f, "Tyres", "EngineBrakingAtTopSpeed", d.engineBrakeTopShare);
	engineBrakeFadeKmh = ReadFloat(f, "Tyres", "EngineBrakingFadeKmh", d.engineBrakeFadeKmh);
	engineBrakeThrottle = ReadFloat(f, "Tyres", "EngineBrakingThrottle", d.engineBrakeThrottle);
	diveSquat = ReadFloat(f, "Tyres", "DiveAndSquat", d.diveSquat);  // build 120
	holdSlopeDeg = ReadFloat(f, "Tyres", "HoldSlopeDeg", d.holdSlopeDeg);
	maxSteerDeg = ReadFloat(f, "Tyres", "MaxSteerDeg", d.maxSteerDeg);
	steerReduceSpeed = ReadFloat(f, "Tyres", "SteerReduceSpeed", d.steerReduceSpeed);
	steerReduceTo = ReadFloat(f, "Tyres", "SteerReduceTo", d.steerReduceTo);
	steerRate = ReadFloat(f, "Tyres", "SteerRate", d.steerRate);
	maxSpeedKmh = ReadFloat(f, "Tyres", "MaxSpeedKmh", d.maxSpeedKmh);

	spinEnabled = ReadInt(f, "Wheelspin", "Enabled", d.spinEnabled ? 1 : 0) != 0;
	spinMaxKmh = ReadFloat(f, "Wheelspin", "MaxKmh", d.spinMaxKmh);
	spinFromThrottle = ReadFloat(f, "Wheelspin", "FromThrottle", d.spinFromThrottle);
	spinSwingDeg = ReadFloat(f, "Wheelspin", "SwingDegPerSec", d.spinSwingDeg);
	spinLooseKmh = ReadFloat(f, "Wheelspin", "FlooredDirtKmh", d.spinLooseKmh);
	spinRoadKmh = ReadFloat(f, "Wheelspin", "FlooredRoadKmh", d.spinRoadKmh);
	tailOutMaxDeg = ReadFloat(f, "Wheelspin", "TailOutMaxDeg", d.tailOutMaxDeg);  // build 121 (new keys are added with their defaults)
	tailOutHardGround = ReadFloat(f, "Wheelspin", "TailOutHardGround", d.tailOutHardGround);
	tailOutFullAtG = ReadFloat(f, "Wheelspin", "TailOutFullAtG", d.tailOutFullAtG);
	tailOutSpinMS = ReadFloat(f, "Wheelspin", "TailOutSpinMS", d.tailOutSpinMS);
	tailOutHz = ReadFloat(f, "Wheelspin", "TailOutHz", d.tailOutHz);
	tailOutDamping = ReadFloat(f, "Wheelspin", "TailOutDamping", d.tailOutDamping);

	handBrakeEnabled = ReadInt(f, "HandBrake", "Enabled", d.handBrakeEnabled ? 1 : 0) != 0;  // build 202
	handBrakeForce = ReadFloat(f, "HandBrake", "ForceN", d.handBrakeForce);
	handBrakeSlideDeg = std::clamp(ReadFloat(f, "HandBrake", "SlideDeg", d.handBrakeSlideDeg), 0.0f, 55.0f);
	handBrakeSlideHardGround = ReadFloat(f, "HandBrake", "SlideHardGround", d.handBrakeSlideHardGround);
	handBrakeSlideHz = ReadFloat(f, "HandBrake", "SlideHz", d.handBrakeSlideHz);
	handBrakeSlideDamping = ReadFloat(f, "HandBrake", "SlideDamping", d.handBrakeSlideDamping);
	handBrakeTurnG = ReadFloat(f, "HandBrake", "TurnG", d.handBrakeTurnG);

	waterDeepM = ReadFloat(f, "Water", "DeepM", d.waterDeepM);  // build 139
	waterDrag = ReadFloat(f, "Water", "DragAt1mDeep", d.waterDrag);
	waterDragPower = ReadFloat(f, "Water", "DragDepthPower", d.waterDragPower);
	waterMaxSlowMS2 = ReadFloat(f, "Water", "MaxSlowingMS2", d.waterMaxSlowMS2);
	waterSinkDrag = ReadFloat(f, "Water", "SinkDragAt1mDeep", d.waterSinkDrag);
	waterSplashes = ReadInt(f, "Water", "Splashes", d.waterSplashes ? 1 : 0) != 0;  // build 140
	waterSplashSize = ReadFloat(f, "Water", "SplashSize", d.waterSplashSize);
	waterSound = ReadInt(f, "Water", "Sound", d.waterSound ? 1 : 0) != 0;
	waterSoundAttenuation = ReadInt(f, "Water", "SoundAttenuation", d.waterSoundAttenuation);
	waterEngineFromM = ReadFloat(f, "Water", "EngineFromM", d.waterEngineFromM);  // build 142
	waterEngineTime = ReadFloat(f, "Water", "EngineTime", d.waterEngineTime);
	waterEngineWear = ReadFloat(f, "Water", "EngineWearPct", d.waterEngineWear);

	assist = ReadFloat(f, "Handling", "Assist", d.assist);
	gripRate = ReadFloat(f, "Handling", "GripRate", d.gripRate);
	yawResponse = ReadFloat(f, "Handling", "YawResponse", d.yawResponse);
	maxYawRateDeg = ReadFloat(f, "Handling", "MaxYawRateDeg", d.maxYawRateDeg);
	uprightK = ReadFloat(f, "Handling", "UprightK", d.uprightK);
	uprightD = ReadFloat(f, "Handling", "UprightD", d.uprightD);
	airUpright = ReadFloat(f, "Handling", "AirUpright", d.airUpright);
	maxTiltDeg = ReadFloat(f, "Handling", "MaxTiltDeg", d.maxTiltDeg);
	maxTiltRateDeg = ReadFloat(f, "Handling", "MaxTiltRateDeg", d.maxTiltRateDeg);
	maxLeanDeg = ReadFloat(f, "Handling", "MaxLeanDeg", d.maxLeanDeg);
	leanRate = ReadFloat(f, "Handling", "LeanRate", d.leanRate);
	leanMinSpeed = ReadFloat(f, "Handling", "LeanMinSpeed", d.leanMinSpeed);
	balanceRate = ReadFloat(f, "Handling", "BalanceRate", d.balanceRate);
	normalSmoothing = ReadFloat(f, "Handling", "NormalSmoothing", d.normalSmoothing);
	rollFollowGround = ReadFloat(f, "Handling", "RollFollowGround", d.rollFollowGround);

	poseEnabled = ReadInt(f, "Rider", "PoseEnabled", d.poseEnabled ? 1 : 0) != 0;
	posePoints = ReadInt(f, "Rider", "PosePoints", d.posePoints);
	poseUpright = ReadFloat(f, "Rider", "Upright", d.poseUpright);
	poseLeanDeg = ReadFloat(f, "Rider", "LeanForwardDeg", d.poseLeanDeg);
	poseHeadLevel = ReadFloat(f, "Rider", "HeadLevel", d.poseHeadLevel);
	poseFingerDownDeg = ReadFloat(f, "Rider", "FingerDownDeg", d.poseFingerDownDeg);
	poseWristBack = ReadFloat(f, "Rider", "WristBackUnits", d.poseWristBack);
	posePalmGap = ReadFloat(f, "Rider", "PalmGapUnits", d.posePalmGap);
	poseAnkleUp = ReadFloat(f, "Rider", "AnkleAbovePegUnits", d.poseAnkleUp);
	poseAnkleBack = ReadFloat(f, "Rider", "AnkleBehindPegUnits", d.poseAnkleBack);
	poseKneeOut = ReadFloat(f, "Rider", "KneeOut", d.poseKneeOut);
	poseElbowOut = ReadFloat(f, "Rider", "ElbowOut", d.poseElbowOut);
	poseFingerTipBendDeg = std::clamp(ReadFloat(f, "Rider", "FingerTipBendDeg", d.poseFingerTipBendDeg), -30.0f, 60.0f);
	poseThumbBendDeg = std::clamp(ReadFloat(f, "Rider", "ThumbBendDeg", d.poseThumbBendDeg), -40.0f, 90.0f);
	pelvisModel = ReadVec3(f, "Rider", "PelvisModel", d.pelvisModel);
	gripModel = ReadVec3(f, "Rider", "LeftGripModel", d.gripModel);
	gripAxisModel = ReadVec3(f, "Rider", "LeftGripAxisModel", d.gripAxisModel);
	pegModel = ReadVec3(f, "Rider", "LeftPegModel", d.pegModel);
	accelLeanDegPerG = ReadFloat(f, "Rider", "AccelLeanDegPerG", d.accelLeanDegPerG);
	maxAccelLeanDeg = ReadFloat(f, "Rider", "MaxAccelLeanDeg", d.maxAccelLeanDeg);
	torsoFreqHz = ReadFloat(f, "Rider", "TorsoFreqHz", d.torsoFreqHz);
	torsoDamping = ReadFloat(f, "Rider", "TorsoDamping", d.torsoDamping);
	bounceGain = ReadFloat(f, "Rider", "BounceGain", d.bounceGain);
	bounceFreqHz = ReadFloat(f, "Rider", "BounceFreqHz", d.bounceFreqHz);
	bounceDamping = ReadFloat(f, "Rider", "BounceDamping", d.bounceDamping);
	maxBounceUnits = ReadFloat(f, "Rider", "MaxBounceUnits", d.maxBounceUnits);
	leanLagFreqHz = ReadFloat(f, "Rider", "LeanLagFreqHz", d.leanLagFreqHz);
	leanLagDamping = ReadFloat(f, "Rider", "LeanLagDamping", d.leanLagDamping);
	clavicleDownDeg = ReadFloat(f, "Rider", "ShoulderDownDeg", d.clavicleDownDeg);
	clavicleBackDeg = ReadFloat(f, "Rider", "ShoulderBackDeg", d.clavicleBackDeg);
	shoulderReachDeg = ReadFloat(f, "Rider", "ShoulderReachDeg", d.shoulderReachDeg);
	speedLeanDeg = ReadFloat(f, "Rider", "SpeedLeanDeg", d.speedLeanDeg);
	speedLeanFullKmh = ReadFloat(f, "Rider", "SpeedLeanFullKmh", d.speedLeanFullKmh);
	rootFromActor3D = ReadInt(f, "Rider", "RootFromActor3D", d.rootFromActor3D ? 1 : 0) != 0;
	poseFromRest = ReadInt(f, "Rider", "PoseFromRestPose", d.poseFromRest ? 1 : 0) != 0;
	poseHipsBackDeg = std::clamp(ReadFloat(f, "Rider", "HipsBackDeg", d.poseHipsBackDeg), -15.0f, 15.0f);
	headTurnPerYawRate = ReadFloat(f, "Rider", "HeadTurnPerYawRate", d.headTurnPerYawRate);
	maxHeadTurnDeg = ReadFloat(f, "Rider", "MaxHeadTurnDeg", d.maxHeadTurnDeg);
	headTurnRate = ReadFloat(f, "Rider", "HeadTurnRate", d.headTurnRate);
	reverseHeadTurnDeg = std::clamp(ReadFloat(f, "Rider", "ReverseHeadTurnDeg", d.reverseHeadTurnDeg), 0.0f, 90.0f);
	reverseTorsoTurnDeg = std::clamp(ReadFloat(f, "Rider", "ReverseTorsoTurnDeg", d.reverseTorsoTurnDeg), 0.0f, 25.0f);
	bumpPitchDegPerG = ReadFloat(f, "Rider", "BumpPitchDegPerG", d.bumpPitchDegPerG);
	camEnabled = ReadInt(f, "Camera", "Enabled", d.camEnabled ? 1 : 0) != 0;
	camLowerBones = ReadInt(f, "Camera", "LowerCameraBones", d.camLowerBones ? 1 : 0) != 0;
	camOverridePosition = ReadInt(f, "Camera", "OverridePosition", d.camOverridePosition ? 1 : 0) != 0;
	camBone1 = ReadString(f, "Camera", "CameraBone", d.camBone1);
	camBone2 = ReadString(f, "Camera", "CameraTargetBone", d.camBone2);
	camPivotHeightM = ReadFloat(f, "Camera", "PivotHeightM", d.camPivotHeightM);
	camDistanceM = ReadFloat(f, "Camera", "DistanceM", d.camDistanceM);
	camMinDistanceM = ReadFloat(f, "Camera", "MinDistanceM", d.camMinDistanceM);
	camMaxDistanceM = ReadFloat(f, "Camera", "MaxDistanceM", d.camMaxDistanceM);
	camZoomInfluence = ReadFloat(f, "Camera", "ZoomInfluence", d.camZoomInfluence);
	camDefaultPitchDeg = ReadFloat(f, "Camera", "DefaultPitchDeg", d.camDefaultPitchDeg);
	camPitchSign = ReadFloat(f, "Camera", "PitchSign", d.camPitchSign);
	camVerticalLagRate = ReadFloat(f, "Camera", "VerticalLagRate", d.camVerticalLagRate);
	camCollision = ReadInt(f, "Camera", "Collision", d.camCollision ? 1 : 0) != 0;
	camCollisionPadM = ReadFloat(f, "Camera", "CollisionPadM", d.camCollisionPadM);
	camCollisionStartM = ReadFloat(f, "Camera", "CollisionStartM", d.camCollisionStartM);
	camCollisionLayers = ReadString(f, "Camera", "CollisionLayers", d.camCollisionLayers);
	camLayerMask = 0;
	{
		std::stringstream ss(camCollisionLayers);
		std::string       tok;
		while (std::getline(ss, tok, ',')) {
			const int l = std::atoi(tok.c_str());
			if (l >= 0 && l < 64 && !tok.empty()) {
				camLayerMask |= 1ull << l;
			}
		}
	}
	fpLookSideDeg = std::clamp(ReadFloat(f, "Camera", "FirstPersonLookSideDeg", d.fpLookSideDeg), 0.0f, 90.0f);
	{
		// build 236: 23 instead of 30, under a new name: every ini has the old one in it, with the 30 the plugin wrote. Another value there is one
		// somebody chose, and is taken over
		constexpr const char* kOld = "FirstPersonLookSideDownDeg";
		float                 start = d.fpLookSideDownDeg;
		if (Platform::IniHasKey(f, "Camera", kOld)) {
			if (const float old = ReadFloat(f, "Camera", kOld, 30.0f); old != 30.0f) {
				start = old;
			}
			Platform::IniRemove(f, "Camera", kOld);
		}
		fpLookSideDownDeg = std::clamp(ReadFloat(f, "Camera", "FirstPersonLookSideAllDownDeg", start), 0.0f, 90.0f);
	}
	fpLookDownDeg = std::clamp(ReadFloat(f, "Camera", "FirstPersonLookDownDeg", d.fpLookDownDeg), 0.0f, 80.0f);
	fpLookUpDeg = std::clamp(ReadFloat(f, "Camera", "FirstPersonLookUpDeg", d.fpLookUpDeg), 0.0f, 80.0f);
	fpStartDownDeg = std::clamp(ReadFloat(f, "Camera", "FirstPersonStartDownDeg", d.fpStartDownDeg), -80.0f, 80.0f);
	fpArms = ReadInt(f, "Camera", "FirstPersonArms", d.fpArms ? 1 : 0) != 0;
	fpBars = ReadInt(f, "Camera", "FirstPersonHandlebar", d.fpBars ? 1 : 0) != 0;
	hideCrosshair = ReadInt(f, "Camera", "HideCrosshair", d.hideCrosshair ? 1 : 0) != 0;
	camCollisionRecoverRate = ReadFloat(f, "Camera", "CollisionRecoverRate", d.camCollisionRecoverRate);
	static_assert(std::tuple_size_v<decltype(boneNames)> == Rider::kBoneCount);
	for (int i = 0; i < Rider::kBoneCount; ++i) {
		const char* def = Rider::BoneName(i);
		boneNames[i] = ReadString(f, "RiderBones", def, def);
	}

	soundEnabled = ReadInt(f, "Sound", "Enabled", d.soundEnabled ? 1 : 0) != 0;
	soundPlugin = ReadString(f, "Sound", "Plugin", d.soundPlugin);
	soundFormID = ReadHex(f, "Sound", "FormID", d.soundFormID);
	soundFlags = ReadInt(f, "Sound", "UsageFlags", d.soundFlags);
	soundPitchIdle = ReadFloat(f, "Sound", "PitchIdle", d.soundPitchIdle);
	soundPitchMax = ReadFloat(f, "Sound", "PitchMax", d.soundPitchMax);
	soundPitchThrottle = ReadFloat(f, "Sound", "PitchFromThrottle", d.soundPitchThrottle);
	soundPitchRate = ReadFloat(f, "Sound", "PitchRate", d.soundPitchRate);
	soundSpinDownSec = ReadFloat(f, "Sound", "SpinDownSec", d.soundSpinDownSec);
	soundAttenuation = ReadInt(f, "Sound", "Attenuation", d.soundAttenuation);
	soundIdleAttenuation = ReadInt(f, "Sound", "IdleAttenuation", d.soundIdleAttenuation);
	soundAirRevs = ReadInt(f, "Sound", "AirRevs", d.soundAirRevs ? 1 : 0) != 0;  // build 118 (new keys are added with their defaults)
	soundAirDelaySec = ReadFloat(f, "Sound", "AirDelaySec", d.soundAirDelaySec);
	soundAirRiseRate = ReadFloat(f, "Sound", "AirRiseRate", d.soundAirRiseRate);
	soundAirFallRate = ReadFloat(f, "Sound", "AirFallRate", d.soundAirFallRate);
	soundLandRate = ReadFloat(f, "Sound", "LandRate", d.soundLandRate);
	soundLandSec = ReadFloat(f, "Sound", "LandSec", d.soundLandSec);
	landingChirp = ReadInt(f, "Sound", "LandingChirp", d.landingChirp ? 1 : 0) != 0;
	landingChirpMinGap = ReadFloat(f, "Sound", "LandingChirpMinGap", d.landingChirpMinGap);
	landingChirpSec = ReadFloat(f, "Sound", "LandingChirpSec", d.landingChirpSec);
	tyreSoundEnabled = ReadInt(f, "Sound", "TireSounds", d.tyreSoundEnabled ? 1 : 0) != 0;
	tyreSquealID = ReadHex(f, "Sound", "TireSquealFormID", d.tyreSquealID);
	tyreDirtID = ReadHex(f, "Sound", "TireDirtFormID", d.tyreDirtID);
	tyreSquealAttenuation = ReadInt(f, "Sound", "TireSquealAttenuation", d.tyreSquealAttenuation);
	tyreDirtAttenuation = ReadInt(f, "Sound", "TireDirtAttenuation", d.tyreDirtAttenuation);
	tyreMinKmh = ReadFloat(f, "Sound", "TireMinKmh", d.tyreMinKmh);
	tyreSlideMS = ReadFloat(f, "Sound", "TireSlideMS", d.tyreSlideMS);

	substepHz = ReadFloat(f, "Physics", "SubstepHz", d.substepHz);
	maxSubsteps = ReadInt(f, "Physics", "MaxSubsteps", d.maxSubsteps);
	resetSpeed = ReadFloat(f, "Physics", "ResetSpeed", d.resetSpeed);
	noContactResetSec = ReadFloat(f, "Physics", "NoContactResetSec", d.noContactResetSec);

	mountDistance = ReadFloat(f, "Ride", "MountDistanceM", d.mountDistance);
	seatHeight = ReadFloat(f, "Ride", "SeatHeightM", d.seatHeight);
	seatOffsetY = ReadFloat(f, "Ride", "SeatOffsetForwardM", d.seatOffsetY);
	bikeCollisionWhileRiding = ReadInt(f, "Ride", "BikeCollisionWhileRiding", d.bikeCollisionWhileRiding ? 1 : 0) != 0;
	holdSeated = ReadInt(f, "Ride", "HoldAsSeated", d.holdSeated ? 1 : 0) != 0;
	clockSource = ReadInt(f, "Ride", "ClockSource", d.clockSource);
	headingFollow = ReadFloat(f, "Ride", "HeadingFollow", d.headingFollow);
	blockFighting = ReadInt(f, "Ride", "BlockFighting", d.blockFighting ? 1 : 0) != 0;
	blockPipboy = ReadInt(f, "Ride", "BlockPipboy", d.blockPipboy ? 1 : 0) != 0;
	inputMode = ReadInt(f, "Ride", "InputMode", d.inputMode);

	activateToRide = ReadInt(f, "Keys", "ActivateToRide", d.activateToRide ? 1 : 0) != 0;
	dismountHoldSec = ReadFloat(f, "Keys", "DismountHoldSec", d.dismountHoldSec);
	holsterOnMount = ReadInt(f, "Keys", "HolsterOnMount", d.holsterOnMount ? 1 : 0) != 0;
	headlightReach = std::clamp(ReadFloat(f, "Headlight", "ReachScale", d.headlightReach), 0.25f, 4.0f);
	coreEnabled = ReadInt(f, "Core", "Enabled", d.coreEnabled ? 1 : 0) != 0;
	coreFormID = ReadHex(f, "Core", "FusionCoreFormID", d.coreFormID);
	coreDrainIdlePctPerMin = ReadFloat(f, "Core", "DrainIdlePctPerMin", d.coreDrainIdlePctPerMin);
	coreDrainThrottlePctPerMin = ReadFloat(f, "Core", "DrainThrottlePctPerMin", d.coreDrainThrottlePctPerMin);
	coreDrainPctPerKm = ReadFloat(f, "Core", "DrainPctPerKm", d.coreDrainPctPerKm);
	crashDamage = ReadFloat(f, "Wear", "CrashDamage", d.crashDamage);
	hitDamage = std::clamp(ReadFloat(f, "Ride", "HitDamage", d.hitDamage), 0.0f, 20.0f);  // build 157
	passenger = ReadInt(f, "Ride", "Passenger", d.passenger ? 1 : 0) != 0;  // build 158
	companionsStayOut = ReadInt(f, "Ride", "CompanionsStayOut", d.companionsStayOut ? 1 : 0) != 0;  // build 238
	footDownTiltDeg = std::clamp(ReadFloat(f, "Ride", "FootDownTiltDeg", d.footDownTiltDeg), 0.0f, 12.0f);  // build 160; below about 2 her foot doesn't reach level ground
	wheelsOldKm = ReadFloat(f, "Wear", "WheelsOldKm", d.wheelsOldKm);
	wheelsPreWarKm = ReadFloat(f, "Wear", "WheelsPreWarKm", d.wheelsPreWarKm);
	coreInsertSound = ReadHex(f, "Core", "InsertSound", d.coreInsertSound);
	coreEmptySound = ReadHex(f, "Core", "EmptySound", d.coreEmptySound);
	coreDepletedSound = ReadHex(f, "Core", "DepletedSound", d.coreDepletedSound);
	coreRingModel = ReadVec3(f, "Core", "SlotModel", d.coreRingModel);
	coreUpModel = ReadVec3(f, "Core", "SlotUpModel", d.coreUpModel);
	dustEnabled = ReadInt(f, "Dust", "Enabled", d.dustEnabled ? 1 : 0) != 0;
	dustScale = ReadFloat(f, "Dust", "Scale", d.dustScale);
	dustMinKmh = ReadFloat(f, "Dust", "MinKmh", d.dustMinKmh);
	dustHardMinKmh = ReadFloat(f, "Dust", "HardGroundMinKmh", d.dustHardMinKmh);
	dustTrailMinKmh = ReadFloat(f, "Dust", "TrailMinKmh", d.dustTrailMinKmh);
	dustLandingSec = ReadFloat(f, "Dust", "LandingPuffSec", d.dustLandingSec);
	dustClouds = ReadInt(f, "Dust", "Clouds", d.dustClouds ? 1 : 0) != 0;  // build 203
	dustCloudMinKmh = ReadFloat(f, "Dust", "CloudMinKmh", d.dustCloudMinKmh);
	dustCloudSize = std::clamp(ReadFloat(f, "Dust", "CloudSize", d.dustCloudSize), 0.1f, 2.0f);
	keyReload = ReadInt(f, "Keys", "ReloadIni", d.keyReload);
	keyThrottle = ReadInt(f, "Keys", "Throttle", d.keyThrottle);
	keyBrake = ReadInt(f, "Keys", "Brake", d.keyBrake);
	keyLeft = ReadInt(f, "Keys", "SteerLeft", d.keyLeft);
	keyRight = ReadInt(f, "Keys", "SteerRight", d.keyRight);
	keyDebugHud = ReadInt(f, "Keys", "DebugHud", d.keyDebugHud);
	keySaveRecording = ReadInt(f, "Keys", "SaveRecording", d.keySaveRecording);

	recEnabled = ReadInt(f, "Recorder", "Enabled", d.recEnabled ? 1 : 0) != 0;
	recKeySec = ReadFloat(f, "Recorder", "KeySaveSec", d.recKeySec);
	recAutoSave = ReadInt(f, "Recorder", "AutoSave", d.recAutoSave ? 1 : 0) != 0;
	recJumpUnits = ReadFloat(f, "Recorder", "JumpUnits", d.recJumpUnits);
	recBeforeSec = ReadFloat(f, "Recorder", "AutoBeforeSec", d.recBeforeSec);
	recAfterSec = ReadFloat(f, "Recorder", "AutoAfterSec", d.recAfterSec);
	recMaxAuto = ReadInt(f, "Recorder", "MaxAutoSaves", d.recMaxAuto);
	recGapSec = ReadFloat(f, "Recorder", "AutoGapSec", d.recGapSec);

	renderMethod = ReadInt(f, "Debug", "RenderMethod", d.renderMethod);
	rayLayer = ReadInt(f, "Debug", "RayLayer", d.rayLayer);
	useGamepad = ReadInt(f, "Debug", "UseGamepad", d.useGamepad ? 1 : 0) != 0;
	renderTranspose = ReadInt(f, "Debug", "RenderTranspose", d.renderTranspose ? 1 : 0) != 0;
	showHud = ReadInt(f, "Debug", "ShowHud", d.showHud ? 1 : 0) != 0;
	testTools = ReadInt(f, "Debug", "TestTools", d.testTools ? 1 : 0) != 0;
	recEnabled = recEnabled && testTools;  // the recorder writes files by itself, so it's one of them
	crashLog = ReadInt(f, "Debug", "CrashLog", d.crashLog ? 1 : 0) != 0;

	// keep values sane
	mass = std::max(mass, 1.0f);
	length = std::max(length, 0.05f);
	width = std::max(width, 0.05f);
	height = std::max(height, 0.05f);
	substepHz = std::clamp(substepHz, 30.0f, 1000.0f);
	maxSubsteps = std::clamp(maxSubsteps, 1, 64);
	assist = std::clamp(assist, 0.0f, 1.0f);
	airUpright = std::clamp(airUpright, 0.0f, 1.0f);
	maxSpeedKmh = std::max(maxSpeedKmh, 5.0f);
	wheels = wheels == 4 ? 4 : 2;
	visualWheelRadius = std::max(visualWheelRadius, 0.05f);
	recKeySec = std::clamp(recKeySec, 1.0f, 30.0f);
	recBeforeSec = std::clamp(recBeforeSec, 0.0f, 10.0f);
	recAfterSec = std::clamp(recAfterSec, 0.0f, 5.0f);
	recJumpUnits = std::max(recJumpUnits, 0.5f);
}

void Settings::LogValues() const
{
	REX::INFO("settings ({}):", Path());
	REX::INFO("  vehicle: form {:08X} mass {} kg, box {} x {} x {} m (L x W x H), gravity {}, linDamp {}, angDamp {}, drag {}, visualOffsetZ {}, spawn {} m ahead",
		crateFormID, mass, length, width, height, gravity, linearDamping, angularDamping, dragCoeff, visualOffsetZ, spawnDistance);
	REX::INFO("  wheels {}: front y {} rear y {}, model yaw {} deg", wheels, frontWheelY, rearWheelY, modelYawDeg);
	REX::INFO("  mesh: split {} ({} form {:03X}), keyframed body {}; parts animated {}: radius {} m spin sign {} steer x{} max {} deg rake {} deg, suspension {} (front +{}/-{} m, rear +-{} m, rate {}/s), axle z {} m",
		useSplitMesh, splitPlugin, splitFormID, keyframedBody, animateParts, visualWheelRadius, spinSign, steerVisualScale, steerVisualMaxDeg, forkRakeDeg,
		suspensionVisual, frontTravelUpM, frontTravelDownM, rearTravelM, suspensionVisualRate, modelAxleZ);
	REX::INFO("  suspension: wheelbase {} track {} rest {} radius {} rayStartAbove {} k {} c {} probeExtra {} floorClearance {} stepMax {} stepLiftRate {}",
		wheelbase, track, restLength, wheelRadius, rayStartAbove, springK, damperC, probeExtra, floorClearance, stepMax, stepLiftRate);
	REX::INFO("  handling: assist {} grip {}/s yawResponse {}/s maxYaw {} deg/s upright k {} d {} air {} maxTilt {} deg maxTiltRate {} deg/s maxSpeed {} km/h lean max {} deg rate {} from {} m/s",
		assist, gripRate, yawResponse, maxYawRateDeg, uprightK, uprightD, airUpright, maxTiltDeg, maxTiltRateDeg, maxSpeedKmh, maxLeanDeg, leanRate, leanMinSpeed);
	REX::INFO("  ride: mount within {} m, seat {} m up / {} m forward, heading follow {}, block fighting {}, block Pip-Boy {}, input mode {}",
		mountDistance, seatHeight, seatOffsetY, headingFollow, blockFighting, blockPipboy, inputMode);
	REX::INFO("  tyres: Cs {} mu {} drive {} reverse {} brake {} rollRes {} steer {} deg (x{} at {} m/s, rate {})",
		corneringStiffness, mu, maxDriveForce, reverseForce, brakeForce, rollingResistance, maxSteerDeg, steerReduceTo, steerReduceSpeed, steerRate);
	REX::INFO("  engine braking: {} N with the throttle closed ({} of it at the top speed), fading out below {} km/h, gone from {} throttle; dive and squat {} of the real effect",
		engineBrakeForce, engineBrakeTopShare, engineBrakeFadeKmh, engineBrakeThrottle, diveSquat);
	REX::INFO("  standing still: holds on slopes up to {} deg; wheelspin {}: up to {} km/h on the brake from {} throttle, swing {} deg/s, floored up to {} km/h on dirt, {} on hard ground",
		holdSlopeDeg, spinEnabled, spinMaxKmh, spinFromThrottle, spinSwingDeg, spinLooseKmh, spinRoadKmh);
	REX::INFO("  tail out while the rear tyre spins: up to {} deg on dirt ({} of it on hard ground), all of it from {} g sideways and {} m/s of spin, spring {} Hz damping {}",
		tailOutMaxDeg, tailOutHardGround, tailOutFullAtG, tailOutSpinMS, tailOutHz, tailOutDamping);
	REX::INFO("  hand brake {}: {} N, the tail out up to {} deg on dirt ({} of it on hard ground), spring {} Hz damping {}, turning at up to {} g",
		handBrakeEnabled ? "on" : "off", handBrakeForce, handBrakeSlideDeg, handBrakeSlideHardGround, handBrakeSlideHz, handBrakeSlideDamping, handBrakeTurnG);
	REX::INFO("  water: too deep from {} m; drag {} N/(m/s)^2 at 1 m deep, with the depth to the power of {}, at most {} m/s^2; sinking {}; splashes {} (size x{}), sound {} (attenuation {:+})",
		waterDeepM, waterDrag, waterDragPower, waterMaxSlowMS2, waterSinkDrag, waterSplashes, waterSplashSize, waterSound, waterSoundAttenuation);
	REX::INFO("  water in the engine: from {} m deep, filling up takes x{} as long, {} % of wear on the way",
		waterEngineFromM, waterEngineTime, waterEngineWear);
	REX::INFO("  physics: {} Hz, max {} substeps, reset at {} m/s or {} s airborne",
		substepHz, maxSubsteps, resetSpeed, noContactResetSec);
	REX::INFO("  keys (VK): reload 0x{:02X} throttle 0x{:02X} brake 0x{:02X} left 0x{:02X} right 0x{:02X} debugHud 0x{:02X}",
		keyReload, keyThrottle, keyBrake, keyLeft, keyRight, keyDebugHud);
	REX::INFO("  rider pose {}: points {} upright {} lean {} deg head {} fingers {} deg, hips back {} deg (from the rest pose: {}); pelvis ({}, {}, {}) grip ({}, {}, {}) peg ({}, {}, {})",
		poseEnabled, posePoints, poseUpright, poseLeanDeg, poseHeadLevel, poseFingerDownDeg, poseHipsBackDeg, poseFromRest,
		pelvisModel[0], pelvisModel[1], pelvisModel[2], gripModel[0], gripModel[1], gripModel[2], pegModel[0], pegModel[1], pegModel[2]);
	REX::INFO("  hands: wrist {} back, palm {} off the grip, fingertips bent {} deg and the thumb {} deg more than the grip pose, elbow out {}, grip axis ({}, {}, {}); motion: accel lean {} deg/g (max {}), torso {} Hz/{}, bounce x{} {} Hz/{} max {}, lean lag {} Hz/{}",
		poseWristBack, posePalmGap, poseFingerTipBendDeg, poseThumbBendDeg, poseElbowOut, gripAxisModel[0], gripAxisModel[1], gripAxisModel[2],
		accelLeanDegPerG, maxAccelLeanDeg, torsoFreqHz, torsoDamping, bounceGain, bounceFreqHz, bounceDamping, maxBounceUnits, leanLagFreqHz, leanLagDamping);
	REX::INFO("  camera bones {} ({}, {}), override position {}, wall check from {} m on layers [{}], hide crosshair {}; through her eyes she looks up to {} deg aside ({} looking all the way down), {} down, {} up from her head, starting {} down; her arms there {}{}",
		camLowerBones, camBone1, camBone2, camOverridePosition, camCollisionStartM, camCollisionLayers, hideCrosshair, fpLookSideDeg, std::min(fpLookSideDownDeg, fpLookSideDeg), fpLookDownDeg, fpLookUpDeg, fpStartDownDeg,
		fpArms ? "on the grips" : "the game's own", fpArms && fpBars ? ", with the handlebar's copy" : "");
	REX::INFO("  posture: shoulders down {} back {} deg; head turn {} per deg/s (max {}, rate {}), bump nod {} deg/g; knees out {}; backing up: head {} deg, upper body {} deg{}",
		clavicleDownDeg, clavicleBackDeg, headTurnPerYawRate, maxHeadTurnDeg, headTurnRate, bumpPitchDegPerG, poseKneeOut, reverseHeadTurnDeg, reverseTorsoTurnDeg,
		reverseHeadTurnDeg > 0.0f ? "" : " (off)");
	REX::INFO("  camera {}: pivot {} m, distance {} m ({}..{}, zoom x{}), pitch {} deg (sign {}), vertical lag {}/s, collision {} pad {} m recover {}/s",
		camEnabled, camPivotHeightM, camDistanceM, camMinDistanceM, camMaxDistanceM, camZoomInfluence, camDefaultPitchDeg, camPitchSign,
		camVerticalLagRate, camCollision, camCollisionPadM, camCollisionRecoverRate);
	REX::INFO("  sound {}: {} engine {:X} flags 0x{:X} pitch {}..{} ({} from the throttle) spin-down {} s attenuation {} (+{} idling); tyres {}: squeal {:X} (-{}) dirt {:X} (-{}) from {} km/h or sliding {} m/s",
		soundEnabled, soundPlugin, soundFormID, soundFlags, soundPitchIdle, soundPitchMax, soundPitchThrottle, soundSpinDownSec, soundAttenuation, soundIdleAttenuation,
		tyreSoundEnabled, tyreSquealID, tyreSquealAttenuation, tyreDirtID, tyreDirtAttenuation, tyreMinKmh, tyreSlideMS);
	REX::INFO("  sound in the air {}: after {} s off the ground, revs climb {}/s and fall {}/s with the throttle; landing pulls them back at {}/s for {} s; landing chirp {}: revs {} of their range off, {} s",
		soundAirRevs, soundAirDelaySec, soundAirRiseRate, soundAirFallRate, soundLandRate, soundLandSec, landingChirp, landingChirpMinGap, landingChirpSec);
	REX::INFO("  wear: crash damage x{}, wheels last {:.0f} km (old) / {:.0f} km (pre-war), less with burnouts and slides (build 216); enemies ridden into: damage x{}; her companion rides along: {}; while she rides her companions {}; at a stop the bike tips {} deg, a foot on the ground", crashDamage, wheelsOldKm / TyreWear::kRolling, wheelsPreWarKm / TyreWear::kRolling, hitDamage, passenger ? "yes" : "no", companionsStayOut ? "stay out of fights" : "fight as they like", footDownTiltDeg);
	REX::INFO("  headlight: reach x{}", headlightReach);
	REX::INFO("  debug: renderMethod {} rayLayer {} gamepad {} renderTranspose {} crash log {} test tools {}", renderMethod, rayLayer, useGamepad, renderTranspose, crashLog, testTools);
	REX::INFO("  ride recorder {}: key {:X} saves the last {} s; automatic saves {} when a body point moves more than {} units in a frame ({} s before, {} s after, at most {}, {} s apart)",
		recEnabled, keySaveRecording, recKeySec, recAutoSave, recJumpUnits, recBeforeSec, recAfterSec, recMaxAuto, recGapSec);
}
