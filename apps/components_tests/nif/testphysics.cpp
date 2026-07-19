#include <components/nif/physics.hpp>

#include <gtest/gtest.h>

namespace Nif
{
    namespace
    {
        using namespace testing;

        constexpr VFS::Path::NormalizedView path("test");

        void writeUInt8(std::uint8_t value, std::ostream& stream)
        {
            stream.write(reinterpret_cast<const char*>(&value), sizeof(value));
        }

        void writeUInt16(std::uint16_t value, std::ostream& stream)
        {
            stream.write(reinterpret_cast<const char*>(&value), sizeof(value));
        }

        void writeUInt32(std::uint32_t value, std::ostream& stream)
        {
            stream.write(reinterpret_cast<const char*>(&value), sizeof(value));
        }

        void writeString(std::string_view value, std::ostream& stream)
        {
            stream.write(value.data(), value.size());
        }

        void writeUInt8SizedString(std::string_view value, std::ostream& stream)
        {
            writeUInt8(static_cast<std::uint8_t>(value.size() + 1), stream);
            writeString(value, stream);
            stream.put(0);
        }

        void writeUInt32SizedString(std::string_view value, std::ostream& stream)
        {
            writeUInt32(static_cast<std::uint32_t>(value.size() + 1), stream);
            writeString(value, stream);
            stream.put(0);
        }

        void writeFloat(float value, std::ostream& stream)
        {
            stream.write(reinterpret_cast<const char*>(&value), sizeof(value));
        }

        void writeVector4(float x, float y, float z, float w, std::ostream& stream)
        {
            writeFloat(x, stream);
            writeFloat(y, stream);
            writeFloat(z, stream);
            writeFloat(w, stream);
        }

        struct NifBhkRagdollTemplateTest : Test
        {
            NifBhkRagdollTemplateTest() { Nif::Reader::setWriteNifDebugLog(true); }
        };

        struct NifBhkRigidBodyTest : Test
        {
            NifBhkRigidBodyTest() { Nif::Reader::setWriteNifDebugLog(true); }
        };

        TEST_F(NifBhkRigidBodyTest, shouldParseHavokQuaternionAsXYZW)
        {
            NIFFile file(path);
            const ToUTF8::StatelessUtf8Encoder* const encoder = nullptr;
            Reader reader(file, encoder);

            std::ostringstream stream;

            writeString("Gamebryo File Format, Version 20.2.0.7\n", stream);
            writeUInt32(NIFStream::generateVersion(20, 2, 0, 7), stream);

            constexpr std::uint8_t endianness = 1;
            writeUInt8(endianness, stream);

            constexpr std::uint32_t userVersion = 11;
            writeUInt32(userVersion, stream);

            constexpr std::uint32_t recordsCount = 1;
            writeUInt32(recordsCount, stream);

            constexpr std::uint32_t bsStreamVersion = 34; // FO3/FNV
            writeUInt32(bsStreamVersion, stream);

            writeUInt8SizedString("author", stream);
            writeUInt8SizedString("process_script", stream);
            writeUInt8SizedString("export_script", stream);

            constexpr std::uint16_t recordTypesCount = 1;
            writeUInt16(recordTypesCount, stream);
            writeUInt32SizedString("bhkRigidBodyT", stream);

            constexpr std::uint16_t recordTypeIndex = 0;
            writeUInt16(recordTypeIndex, stream);

            constexpr std::uint32_t recordSize = 0;
            writeUInt32(recordSize, stream);

            constexpr std::uint32_t stringsCount = 0;
            writeUInt32(stringsCount, stream);
            constexpr std::uint32_t maxStringSize = 0;
            writeUInt32(maxStringSize, stream);

            constexpr std::uint32_t groupsCount = 0;
            writeUInt32(groupsCount, stream);

            // bhkWorldObject
            writeUInt32(0xffffffff, stream); // shape: null ref
            writeUInt32(4, stream); // HavokFilter: layer 4 (CLUTTER), flags 0, group 0
            // bhkWorldObjectCInfo
            writeUInt32(0, stream); // unused
            writeUInt8(1, stream); // broad phase type
            writeUInt8(0, stream);
            writeUInt8(0, stream);
            writeUInt8(0, stream); // unused
            writeUInt32(0, stream); // property data
            writeUInt32(0, stream); // property size
            writeUInt32(0, stream); // property capacity and flags
            // bhkEntityCInfo
            writeUInt8(1, stream); // response type
            writeUInt8(0, stream); // unused
            writeUInt16(0, stream); // process contact delay
            // bhkRigidBodyCInfo
            writeUInt32(0, stream); // unused
            writeUInt32(4, stream); // HavokFilter copy
            writeUInt32(0, stream); // unused
            writeUInt8(1, stream); // response type
            writeUInt8(0, stream); // unused
            writeUInt16(0, stream); // process contact delay
            writeUInt32(0, stream); // unused (BS version < 83)
            writeVector4(9.f, 10.f, 11.f, 12.f, stream); // translation
            writeVector4(1.f, 2.f, 3.f, 4.f, stream); // rotation: hkQuaternion x,y,z,w
            writeVector4(0.f, 0.f, 0.f, 0.f, stream); // linear velocity
            writeVector4(0.f, 0.f, 0.f, 0.f, stream); // angular velocity
            for (int row = 0; row < 3; ++row)
            {
                writeFloat(0.f, stream);
                writeFloat(0.f, stream);
                writeFloat(0.f, stream);
                writeUInt32(0, stream); // inertia tensor row padding
            }
            writeVector4(0.f, 0.f, 0.f, 0.f, stream); // center
            writeFloat(1.f, stream); // mass
            writeFloat(0.f, stream); // linear damping
            writeFloat(0.f, stream); // angular damping
            writeFloat(0.5f, stream); // friction
            writeFloat(0.4f, stream); // restitution
            writeFloat(100.f, stream); // max linear velocity
            writeFloat(100.f, stream); // max angular velocity
            writeFloat(0.15f, stream); // penetration depth
            writeUInt8(7, stream); // motion type: fixed
            writeUInt8(1, stream); // deactivator type
            writeUInt8(1, stream); // solver deactivation
            writeUInt8(1, stream); // quality type
            writeUInt32(0, stream); // unused
            writeUInt32(0, stream); // unused
            writeUInt32(0, stream); // unused
            // bhkRigidBody
            writeUInt32(0, stream); // constraints count
            writeUInt32(0, stream); // body flags (BS version < 76)

            constexpr std::uint32_t rootsCount = 0;
            writeUInt32(rootsCount, stream);

            const std::string buffer = stream.str();

            std::unique_ptr<std::istringstream> input = std::make_unique<std::istringstream>(buffer);
            input->exceptions(std::ios::failbit | std::ios_base::badbit);

            reader.parse(std::move(input));

            const Record* const record = reader.getRecord(0);
            ASSERT_NE(record, nullptr);
            EXPECT_EQ(record->mRecordType, RC_bhkRigidBodyT);

            const bhkRigidBody* const typed = dynamic_cast<const bhkRigidBody*>(record);
            ASSERT_NE(typed, nullptr);
            EXPECT_EQ(typed->mInfo.mTranslation, osg::Vec4f(9, 10, 11, 12));
            EXPECT_EQ(typed->mInfo.mRotation, osg::Quat(1, 2, 3, 4));
            EXPECT_EQ(typed->mInfo.mMass, 1.f);
        }

        TEST_F(NifBhkRagdollTemplateTest, shouldParseRecord)
        {
            NIFFile file(path);
            const ToUTF8::StatelessUtf8Encoder* const encoder = nullptr;
            Reader reader(file, encoder);

            std::ostringstream stream;

            writeString("Gamebryo File Format, Version 20.2.0.7\n", stream);
            writeUInt32(NIFStream::generateVersion(20, 2, 0, 7), stream);

            constexpr std::uint8_t endianness = 1;
            writeUInt8(endianness, stream);

            constexpr std::uint32_t userVersion = 11;
            writeUInt32(userVersion, stream);

            constexpr std::uint32_t recordsCount = 2;
            writeUInt32(recordsCount, stream);

            constexpr std::uint32_t bsStreamVersion = 34;
            writeUInt32(bsStreamVersion, stream);

            writeUInt8SizedString("author", stream);
            writeUInt8SizedString("process_script", stream);
            writeUInt8SizedString("export_script", stream);

            constexpr std::uint16_t recordTypesCount = 2;
            writeUInt16(recordTypesCount, stream);

            constexpr std::uint16_t bhkRagdollTemplateTypeIndex = 0;
            writeUInt32SizedString("bhkRagdollTemplate", stream);

            constexpr std::uint16_t bhkRagdollTemplateDataTypeIndex = 1;
            writeUInt32SizedString("bhkRagdollTemplateData", stream);

            writeUInt16(bhkRagdollTemplateTypeIndex, stream);
            writeUInt16(bhkRagdollTemplateDataTypeIndex, stream);

            for (std::uint32_t i = 0; i < recordsCount; ++i)
            {
                constexpr std::uint32_t recordSize = 0;
                writeUInt32(recordSize, stream);
            }

            constexpr std::uint32_t stringsCount = 2;
            writeUInt32(stringsCount, stream);

            constexpr std::uint32_t maxStringSize = 0;
            writeUInt32(maxStringSize, stream);

            constexpr std::uint32_t bhkRagdollTemplateNameIndex = 0;
            writeUInt32SizedString("bhkRagdollTemplateName", stream);

            constexpr std::uint32_t bhkRagdollTemplateDataNameIndex = 1;
            writeUInt32SizedString("bhkRagdollTemplateDataName", stream);

            constexpr std::uint32_t groupsCount = 0;
            writeUInt32(groupsCount, stream);

            writeUInt32(bhkRagdollTemplateNameIndex, stream);

            constexpr std::uint32_t bonesCount = 1;
            writeUInt32(bonesCount, stream);

            constexpr std::uint32_t bhkRagdollTemplateDataIndex = 1;
            writeUInt32(bhkRagdollTemplateDataIndex, stream);

            writeUInt32(bhkRagdollTemplateDataNameIndex, stream);

            constexpr float mass = 1.1f;
            writeFloat(mass, stream);

            constexpr float restitution = 2.2f;
            writeFloat(restitution, stream);

            constexpr float friction = 3.3f;
            writeFloat(friction, stream);

            constexpr float radius = 4.4f;
            writeFloat(radius, stream);

            constexpr std::uint32_t havokMaterial = 42;
            writeUInt32(havokMaterial, stream);

            constexpr std::uint32_t constraintsCount = 0;
            writeUInt32(constraintsCount, stream);

            constexpr std::uint32_t rootsCount = 0;
            writeUInt32(rootsCount, stream);

            const std::string buffer = stream.str();

            std::unique_ptr<std::istringstream> input = std::make_unique<std::istringstream>(buffer);
            input->exceptions(std::ios::failbit | std::ios_base::badbit);

            reader.parse(std::move(input));

            {
                const Record* const record = reader.getRecord(0);
                ASSERT_NE(record, nullptr);
                EXPECT_EQ(record->mRecordIndex, 0);
                EXPECT_EQ(record->mRecordName, "bhkRagdollTemplate");
                EXPECT_EQ(record->mRecordType, RC_bhkRagdollTemplate);

                const bhkRagdollTemplate* const typed = dynamic_cast<const bhkRagdollTemplate*>(record);
                ASSERT_NE(typed, nullptr);
                EXPECT_EQ(typed->mName, "bhkRagdollTemplateName");
                EXPECT_EQ(typed->mBones.size(), 1);
                EXPECT_NE(typed->mBones[0].getPtr(), nullptr);
            }

            {
                const Record* const record = reader.getRecord(1);
                ASSERT_NE(record, nullptr);
                EXPECT_EQ(record->mRecordIndex, 1);
                EXPECT_EQ(record->mRecordName, "bhkRagdollTemplateData");
                EXPECT_EQ(record->mRecordType, RC_bhkRagdollTemplateData);

                const bhkRagdollTemplateData* const typed = dynamic_cast<const bhkRagdollTemplateData*>(record);
                ASSERT_NE(typed, nullptr);
                EXPECT_EQ(typed->mName, "bhkRagdollTemplateDataName");
                EXPECT_EQ(typed->mMass, mass);
                EXPECT_EQ(typed->mRestitution, restitution);
                EXPECT_EQ(typed->mFriction, friction);
                EXPECT_EQ(typed->mRadius, radius);
                EXPECT_EQ(typed->mHavokMaterial.mMaterial, havokMaterial);
                EXPECT_EQ(typed->mConstraints.size(), 0);
            }
        }
    }
}
