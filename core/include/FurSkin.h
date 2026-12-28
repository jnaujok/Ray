/*************************************************************************
*   CFurSkin                                                             *
*                                                                        *
*   How a skin that bends carries what grows on it (2.2). Hairs are      *
*   planted on the skin at rest; when it bends, each goes with its own   *
*   spot of its own face, and turns as the skin round that spot has.     *
*                                                                        *
*   A face's turn is worked out from its corners, at rest and bent: with *
*   its normal, and within its plane by the rotation nearest to how it   *
*   has been stretched. A corner's is the mean of the faces round it (by *
*   their areas, across seams in the surface coordinates too), and a     *
*   root's is blended from its face's corners, so fur doesn't part along *
*   the edges of the faces.                                              *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/

#ifndef __FURSKIN_H__
#define __FURSKIN_H__

#include "Mesh.h"

#include <vector>

class CFurSkin
{
    public:
            // The skin bent: its corners' places (x, y, z each) and turns
            // (quaternions, by m_anSame).
        struct SBent
        {
            std::vector<double> anAt;
            std::vector<double> anTurn;
        };

            // How a spot of the skin has been carried.
        struct SFrame
        {
            double  anAt[ 3 ];
            double  aanTurn[ 3 ][ 3 ];

            void    Direction( const double anIn[ 3 ], double anOut[ 3 ] ) const
                    {
                        for ( int nRow = 0; nRow < 3; nRow++ )
                            anOut[ nRow ] = ( aanTurn[ nRow ][ 0 ] * anIn[ 0 ] ) + ( aanTurn[ nRow ][ 1 ] * anIn[ 1 ] ) + ( aanTurn[ nRow ][ 2 ] * anIn[ 2 ] );
                    }
        };

    protected:
            // A face at rest: two directions along it and its normal, and
            // the inverse of its edges in the first two.
        struct SFace
        {
            double  aanAxes[ 3 ][ 3 ];
            double  anInverse[ 4 ];
        };

        std::vector<int>    m_anCorners;    // three to a face
        std::vector<int>    m_anSame;       // for each corner, the first in its place
        std::vector<SFace>  m_aoFaces;

    public:
                            CFurSkin( const CMesh::SGeometry &oRest );

            /// The skin with its corners at aoVertices, in the order of the
            /// geometry at rest.
        void                Bend( const std::vector<CVector> &aoVertices, SBent &oBent ) const;
            /// Where face nFace's spot, by its corners' shares, has gone.
        void                Carry( const SBent &oBent, int nFace, const double anShare[ 3 ], SFrame &oFrame ) const;
        const std::vector<int> &GetCorners( void ) const { return m_anCorners; }
};

#endif // __FURSKIN_H__
