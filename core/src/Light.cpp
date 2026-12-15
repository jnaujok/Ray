    #include "Globals.h"
#include "SharedLights.h"

#include "Light.h"
#include "Filters.h"
#include "Sampling.h"
#include "SceneJson.h"

#include <math.h>
#include <string.h>
#include <algorithm>



CLight::CLight( void ) :
m_nAttenuation( ATTENUATION_NONE ),
m_nDistance( 1.0 ),
m_nFilterSize( 1.0 ),
m_oTint( 1.0, 1.0, 1.0 ),
m_nIntensity( 1.0 ),
m_nProfile( PROFILE_SMOOTHSTEP ),
m_nExponent( 8.0 ),
m_nSpread( 0.0 ),
m_nHotspot( 0.0 ),
m_nRim( 0.35 )
{
}

CLight::CLight( FLT nRed, FLT nGreen, FLT nBlue, FLT nX, FLT nY, FLT nZ ) :
m_oColor( nRed, nGreen, nBlue ), m_oPosition( nX, nY, nZ ),
m_nAttenuation( ATTENUATION_NONE ),
m_nDistance( 1.0 ),
m_nFilterSize( 1.0 ),
m_oTint( 1.0, 1.0, 1.0 ),
m_nIntensity( 1.0 ),
m_nProfile( PROFILE_SMOOTHSTEP ),
m_nExponent( 8.0 ),
m_nSpread( 0.0 ),
m_nHotspot( 0.0 ),
m_nRim( 0.35 )
{
}

CLight::~CLight( void )
{
}

namespace
{
    const char *const s_astrAttenuations[] = { "none", "inverse", "inverseSquare" };
    const char *const s_astrProfiles[] = { "smoothstep", "linear", "cosine", "gaussian", "fresnel", "table" };
}

FLT CLight::ProfileFactor( FLT nCos, FLT nAngle, FLT nFalloff ) const
{
        // The edge's fall, then the beam's shape inside the cone: the shared
        // code's (SharedLights.h), as the GPU works it out.
    return RayShared::ProfileFactor<FLT>( nCos, nAngle, nFalloff, m_nProfile, m_nExponent, m_nSpread, m_nHotspot, m_nRim,
                                          m_anTable.empty() ? NULL : &m_anTable[ 0 ], (int)m_anTable.size() );
}

void CLight::FilterAt( const CVector &oPoint, const CVector &oToLight, STexturePoint &oAt ) const
{
        // All around: the direction from the light, as a point on a sphere
        // of the filter's size (for solid textures) and as longitude and
        // latitude (for images).
    CVector oFromLight( oToLight );

    (void)oPoint;
    oFromLight = oFromLight * -1.0;
    oFromLight.Normalize();
    oAt.oPoint = oFromLight * m_nFilterSize;
    oAt.nU = (FLT)( ( atan2( (double)oFromLight.GetZ(), (double)oFromLight.GetX() ) / ( 2.0 * PI ) ) + 0.5 );
    oAt.nV = (FLT)( acos( (double)(std::max)( (FLT)-1.0, (std::min)( (FLT)1.0, oFromLight.GetY() ) ) ) / PI );
    oAt.bHasUV = TRUE;
}

CColor CLight::ShadeAt( const CVector &oPoint, const CVector &oToLight )
{
    CColor oLight( GetShade( oToLight ) );

    if ( m_nSpectrum >= 0 )
        oLight = CColor( oLight.GetR() * m_oSpectrum.GetR(), oLight.GetG() * m_oSpectrum.GetG(), oLight.GetB() * m_oSpectrum.GetB() );

    if ( m_nAttenuation != ATTENUATION_NONE )
    {
        CVector oTo( oToLight );

        oLight = oLight * RayShared::Fade<FLT>( m_nAttenuation, m_nDistance, oTo.Magnitude() );
    }
    if ( m_pFilter )
    {
        STexturePoint oAt;

        oAt.bHasUV = FALSE;
        oAt.bHasColor = FALSE;
        oAt.nU = oAt.nV = 0.0;

            // Projected from the light's middle (its position, or along a
            // sun's direction), not the point of an area light this sample
            // comes from, so the picture stays sharp, as a projector's slide
            // does, instead of breaking into grain.
        CVector oFrom( oPoint );
        CVector oToMiddle( ToLight( oFrom ) );

        FilterAt( oPoint, oToMiddle, oAt );

        CColor oFilter( m_pFilter->ColorAt( oAt ) );

        oLight = CColor( oLight.GetR() * oFilter.GetR(), oLight.GetG() * oFilter.GetG(), oLight.GetB() * oFilter.GetB() );
    }
    if ( m_oTint.IsMapped() || m_nIntensity.IsMapped() || m_nIntensity.Get() != 1.0 || HasTint() )
    {
            // The light's color and strength where it lands: a texture there
            // is read at the lit point in the scene, so the light that
            // arrives depends on where it arrives.
        CMapPoint   oAt = CMapPoint::InSpace( oPoint, NULL );
        CColor      oTint( m_oTint.At( oAt ) );

        oLight = CColor( oLight.GetR() * oTint.GetR(), oLight.GetG() * oTint.GetG(), oLight.GetB() * oTint.GetB() ) *
                 m_nIntensity.At( oAt );
    }
    return oLight;
}

BOOL CLight::HasTint( void ) const
{
    CColor oTint( m_oTint.Get() );

    return ( oTint.GetR() != 1.0 || oTint.GetG() != 1.0 || oTint.GetB() != 1.0 ) ? TRUE : FALSE;
}

void CLight::OptionsToJson( IASLib::CObjectNode &oNode, BOOL bProfile ) const
{
    if ( m_oTint.IsMapped() || HasTint() )
        m_oTint.Write( oNode, "tint" );
    if ( m_nIntensity.IsMapped() || m_nIntensity.Get() != 1.0 )
        m_nIntensity.Write( oNode, "intensity" );
    CFilters::WriteSpectrum( oNode, m_nSpectrum, m_nKelvin );
    if ( m_nAttenuation != ATTENUATION_NONE )
    {
        oNode.put( "attenuation", s_astrAttenuations[ m_nAttenuation ] );
        RayJson::PutNumber( oNode, "distance", m_nDistance );
    }
    if ( bProfile && m_nProfile != PROFILE_SMOOTHSTEP )
    {
        oNode.put( "profile", s_astrProfiles[ m_nProfile ] );
        switch ( m_nProfile )
        {
            case PROFILE_COSINE:
                RayJson::PutNumber( oNode, "exponent", m_nExponent );
                break;
            case PROFILE_GAUSSIAN:
                if ( m_nSpread > 0.0 )
                    RayJson::PutNumber( oNode, "spread", m_nSpread );
                break;
            case PROFILE_FRESNEL:
                if ( m_nHotspot > 0.0 )
                    RayJson::PutNumber( oNode, "hotspot", m_nHotspot );
                RayJson::PutNumber( oNode, "rim", m_nRim );
                break;
            case PROFILE_TABLE:
            {
                IASLib::CArrayNode *pTable = oNode.putArray( "table" );

                for ( size_t nIndex = 0; nIndex < m_anTable.size(); nIndex++ )
                    pTable->add( RayJson::Rounded( (double)m_anTable[ nIndex ] ) );
                break;
            }
            default:
                break;
        }
    }
    if ( m_pFilter )
    {
        IASLib::CObjectNode *pFilter = oNode.putObject( "filter" );

        m_pFilter->Write( *pFilter, "texture" );
        RayJson::PutNumber( *pFilter, "size", m_nFilterSize );
    }
}

namespace
{
    BOOL PickName( const IASLib::CJsonNode &oNode, const char *strKey, const char *const *astrNames, int nNames, int &nValue,
                   const char *strChoices )
    {
        std::string strName;

        if ( ! RayJson::GetString( oNode, strKey, strName, FALSE ) )
            return FALSE;
        if ( strName.empty() )
            return TRUE;
        for ( int nIndex = 0; nIndex < nNames; nIndex++ )
        {
            if ( strName == astrNames[ nIndex ] )
            {
                nValue = nIndex;
                return TRUE;
            }
        }

        RayJson::CWhere oWhere( strKey );

        return RayJson::Fail( std::string( "must be " ) + strChoices );
    }
}

BOOL CLight::OptionsFromJson( const IASLib::CJsonNode &oNode, BOOL bAttenuation, BOOL bProfile )
{
    if ( ! m_oTint.Read( oNode, "tint", FALSE ) ||
         ! m_nIntensity.Read( oNode, "intensity", FALSE ) ||
         ! CFilters::ReadSpectrum( oNode, m_nSpectrum, m_nKelvin, m_oSpectrum ) )
        return FALSE;
    if ( ! m_nIntensity.IsMapped() && ! ( m_nIntensity.Get() >= 0.0 && m_nIntensity.Get() <= 1.0e6 ) )
    {
        RayJson::CWhere oWhere( "intensity" );

        return RayJson::Fail( "must be 0 or more" );
    }
    m_nIntensity.SetRange( 0.0, 1.0e6 );
    if ( bAttenuation )
    {
        if ( ! PickName( oNode, "attenuation", s_astrAttenuations, 3, m_nAttenuation,
                         "\"none\", \"inverse\" or \"inverseSquare\"" ) ||
             ! RayJson::GetNumber( oNode, "distance", m_nDistance, FALSE ) )
            return FALSE;
        if ( ! ( m_nDistance > 0.0 ) )
        {
            RayJson::CWhere oWhere( "distance" );

            return RayJson::Fail( "must be more than 0" );
        }
    }
    if ( bProfile )
    {
        if ( ! PickName( oNode, "profile", s_astrProfiles, 6, m_nProfile,
                         "\"smoothstep\", \"linear\", \"cosine\", \"gaussian\", \"fresnel\" or \"table\"" ) ||
             ! RayJson::GetNumber( oNode, "exponent", m_nExponent, FALSE ) ||
             ! RayJson::GetNumber( oNode, "spread", m_nSpread, FALSE ) ||
             ! RayJson::GetNumber( oNode, "hotspot", m_nHotspot, FALSE ) ||
             ! RayJson::GetNumber( oNode, "rim", m_nRim, FALSE ) )
            return FALSE;
        if ( ! ( m_nExponent >= 0.0 && m_nExponent <= 1000.0 ) )
        {
            RayJson::CWhere oWhere( "exponent" );

            return RayJson::Fail( "must be from 0 to 1000" );
        }
        if ( ! ( m_nSpread >= 0.0 ) || ! ( m_nHotspot >= 0.0 ) )
            return RayJson::Fail( "spread and hotspot must be 0 or more degrees" );
        if ( ! ( m_nRim >= 0.0 && m_nRim <= 1.0 ) )
        {
            RayJson::CWhere oWhere( "rim" );

            return RayJson::Fail( "must be from 0 to 1" );
        }

        const IASLib::CJsonNode *pTable = oNode.get( "table" );

        if ( pTable )
        {
            RayJson::CWhere oWhere( "table" );

            if ( ! pTable->isArray() || pTable->size() < 1 )
                return RayJson::Fail( "must be an array of one or more numbers (brightness from the axis to the edge)" );
            m_anTable.clear();
            for ( int nIndex = 0; nIndex < pTable->size(); nIndex++ )
            {
                const IASLib::CJsonNode *pValue = pTable->get( nIndex );

                if ( ! pValue->isNumber() || ! ( pValue->asDouble() >= 0.0 ) )
                    return RayJson::Fail( "must hold numbers of 0 or more" );
                m_anTable.push_back( (FLT)pValue->asDouble() );
            }
        }
        if ( m_nProfile == PROFILE_TABLE && m_anTable.empty() )
            return RayJson::Fail( "a \"table\" profile needs a \"table\" of brightnesses" );
    }

    const IASLib::CJsonNode *pFilter = oNode.get( "filter" );

    if ( pFilter )
    {
        static const char *const astrFields[] = { "texture", "size", NULL };
        RayJson::CWhere          oWhere( "filter" );

        if ( ! pFilter->isObject() )
            return RayJson::Fail( "must be an object with a \"texture\"" );
        if ( ! RayJson::OnlyFields( *pFilter, astrFields ) ||
             ! RayJson::GetNumber( *pFilter, "size", m_nFilterSize, FALSE ) )
            return FALSE;
        if ( ! ( m_nFilterSize > 0.0 ) )
        {
            RayJson::CWhere oSize( "size" );

            return RayJson::Fail( "must be more than 0" );
        }

        const IASLib::CJsonNode *pTexture = pFilter->get( "texture" );

        if ( pTexture == NULL )
            return RayJson::Fail( "needs a \"texture\"" );

        RayJson::CWhere oTexture( "texture" );
        CTexture       *pNew = CTexture::Read( *pTexture );

        if ( pNew == NULL )
            return FALSE;
        m_pFilter.reset( pNew );
    }
    return TRUE;
}

BOOL CLight::OnlyLightFields( const IASLib::CJsonNode &oNode, const char *const *astrOwn, BOOL bAttenuation, BOOL bProfile )
{
    std::vector<const char *>   astrFields;

    for ( int nIndex = 0; astrOwn[ nIndex ]; nIndex++ )
        astrFields.push_back( astrOwn[ nIndex ] );
    astrFields.push_back( "filter" );
    astrFields.push_back( "tint" );
    astrFields.push_back( "intensity" );
    astrFields.push_back( "spectrum" );
    astrFields.push_back( "kelvin" );
    if ( bAttenuation )
    {
        astrFields.push_back( "attenuation" );
        astrFields.push_back( "distance" );
    }
    if ( bProfile )
    {
        static const char *const astrProfile[] = { "profile", "exponent", "spread", "hotspot", "rim", "table", NULL };

        for ( int nIndex = 0; astrProfile[ nIndex ]; nIndex++ )
            astrFields.push_back( astrProfile[ nIndex ] );
    }
    astrFields.push_back( NULL );
    return RayJson::OnlyFields( oNode, &astrFields[ 0 ] );
}
