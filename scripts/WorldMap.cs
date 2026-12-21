using Godot;
using System.Collections.Generic;

namespace Nexus
{
    // Dibuja y define el mapa de 400x400m: parque, plaza, edificios, calles y postes de luz.
    public partial class WorldMap : Node2D
    {
        public enum Surface
        {
            Grass,
            Sidewalk,
            Asphalt
        }

        public const float MetersToPixels = 8f;
        public const float MapSizeMeters = 400f;

        // Banda de asfalto (cruz de calles) en metros
        private static readonly Rect2 RoadH = new Rect2(0, 190, MapSizeMeters, 20);
        private static readonly Rect2 RoadV = new Rect2(190, 0, 20, MapSizeMeters);

        // Veredas a los costados de cada calle
        private static readonly Rect2[] Sidewalks = new Rect2[]
        {
            new Rect2(0, 185, MapSizeMeters, 5),   // borde norte calle horizontal
            new Rect2(0, 210, MapSizeMeters, 5),   // borde sur calle horizontal
            new Rect2(185, 0, 5, MapSizeMeters),   // borde oeste calle vertical
            new Rect2(210, 0, 5, MapSizeMeters),   // borde este calle vertical
        };

        // Plaza (pavimentada, cuadrante inferior-izquierdo)
        private static readonly Rect2 Plaza = new Rect2(10, 225, 170, 165);

        // Edificios (cuadrantes derechos)
        public static readonly List<Rect2> Buildings = new List<Rect2>
        {
            new Rect2(240, 20, 60, 50),
            new Rect2(320, 20, 55, 70),
            new Rect2(240, 110, 70, 55),
            new Rect2(240, 260, 65, 60),
            new Rect2(330, 300, 55, 80),
            new Rect2(250, 340, 55, 45),
        };

        // Árboles (parque y bordes de plaza)
        public static readonly List<Vector2> Trees = new List<Vector2>
        {
            new Vector2(30, 30), new Vector2(60, 50), new Vector2(100, 25),
            new Vector2(140, 60), new Vector2(40, 100), new Vector2(90, 110),
            new Vector2(150, 140), new Vector2(60, 150), new Vector2(20, 160),
            new Vector2(130, 30), new Vector2(170, 90), new Vector2(100, 160),
            new Vector2(15, 220), new Vector2(15, 300), new Vector2(15, 380),
            new Vector2(90, 220), new Vector2(185, 300), new Vector2(90, 395),
        };

        // Postes de luz (a los dos lados de cada calle, cada 40m)
        public static readonly List<Vector2> LightPoles = BuildLightPoles();

        private static List<Vector2> BuildLightPoles()
        {
            var poles = new List<Vector2>();
            for (float d = 20; d < MapSizeMeters; d += 40)
            {
                poles.Add(new Vector2(d, 182)); // calle horizontal, lado norte
                poles.Add(new Vector2(d, 218)); // calle horizontal, lado sur
                poles.Add(new Vector2(182, d)); // calle vertical, lado oeste
                poles.Add(new Vector2(218, d)); // calle vertical, lado este
            }
            return poles;
        }

        public override void _Ready()
        {
            QueueRedraw();
        }

        public Surface GetSurfaceAt(Vector2 posMeters)
        {
            if (RoadH.HasPoint(posMeters) || RoadV.HasPoint(posMeters))
                return Surface.Asphalt;

            foreach (var sw in Sidewalks)
                if (sw.HasPoint(posMeters))
                    return Surface.Sidewalk;

            if (Plaza.HasPoint(posMeters))
                return Surface.Sidewalk;

            return Surface.Grass;
        }

        public bool IsBlocked(Vector2 posMeters)
        {
            if (posMeters.X < 2 || posMeters.Y < 2 || posMeters.X > MapSizeMeters - 2 || posMeters.Y > MapSizeMeters - 2)
                return true;

            foreach (var b in Buildings)
                if (b.HasPoint(posMeters))
                    return true;

            return false;
        }

        public override void _Draw()
        {
            float s = MetersToPixels;

            // Base: pasto en todo el mapa
            DrawRect(new Rect2(0, 0, MapSizeMeters * s, MapSizeMeters * s), new Color(0.31f, 0.49f, 0.33f));

            // Plaza (pavimento claro)
            DrawRect(new Rect2(Plaza.Position * s, Plaza.Size * s), new Color(0.78f, 0.76f, 0.70f));
            // patrón simple de baldosas
            for (float x = Plaza.Position.X; x < Plaza.Position.X + Plaza.Size.X; x += 10)
                DrawLine(new Vector2(x * s, Plaza.Position.Y * s), new Vector2(x * s, (Plaza.Position.Y + Plaza.Size.Y) * s), new Color(0.65f, 0.63f, 0.58f), 1);
            for (float y = Plaza.Position.Y; y < Plaza.Position.Y + Plaza.Size.Y; y += 10)
                DrawLine(new Vector2(Plaza.Position.X * s, y * s), new Vector2((Plaza.Position.X + Plaza.Size.X) * s, y * s), new Color(0.65f, 0.63f, 0.58f), 1);

            // Veredas
            var swColor = new Color(0.72f, 0.72f, 0.72f);
            foreach (var sw in Sidewalks)
                DrawRect(new Rect2(sw.Position * s, sw.Size * s), swColor);

            // Calles de asfalto
            var roadColor = new Color(0.18f, 0.18f, 0.2f);
            DrawRect(new Rect2(RoadH.Position * s, RoadH.Size * s), roadColor);
            DrawRect(new Rect2(RoadV.Position * s, RoadV.Size * s), roadColor);
            // línea central amarilla
            var yellow = new Color(0.85f, 0.75f, 0.2f);
            DrawLine(new Vector2(0, 200 * s), new Vector2(MapSizeMeters * s, 200 * s), yellow, 2);
            DrawLine(new Vector2(200 * s, 0), new Vector2(200 * s, MapSizeMeters * s), yellow, 2);

            // Edificios
            var buildingColor = new Color(0.55f, 0.5f, 0.45f);
            var roofColor = new Color(0.4f, 0.32f, 0.28f);
            foreach (var b in Buildings)
            {
                DrawRect(new Rect2(b.Position * s, b.Size * s), buildingColor);
                DrawRect(new Rect2(b.Position * s, new Vector2(b.Size.X * s, 6)), roofColor);
            }

            // Árboles (copa + tronco)
            foreach (var t in Trees)
            {
                var p = t * s;
                DrawCircle(p, 10, new Color(0.18f, 0.4f, 0.2f));
                DrawCircle(p, 7, new Color(0.24f, 0.5f, 0.26f));
                DrawRect(new Rect2(p.X - 1.5f, p.Y + 6, 3, 6), new Color(0.3f, 0.2f, 0.1f));
            }

            // Postes de luz (de día, apagados)
            foreach (var pole in LightPoles)
            {
                var p = pole * s;
                DrawLine(p, p - new Vector2(0, 22), new Color(0.3f, 0.3f, 0.32f), 2);
                DrawCircle(p - new Vector2(0, 22), 3, new Color(0.5f, 0.5f, 0.45f));
            }
        }
    }
}
