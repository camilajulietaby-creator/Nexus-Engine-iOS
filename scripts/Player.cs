using Godot;

namespace Nexus
{
    public partial class Player : CharacterBody2D
    {
        [Export] public float SpeedMetersPerSecond = 4.5f;

        private WorldMap _world;
        private AudioStreamPlayer2D _stepGrass;
        private AudioStreamPlayer2D _stepSidewalk;
        private AudioStreamPlayer2D _stepAsphalt;

        private float _stepTimer = 0f;
        private Vector2 _facing = Vector2.Down;

        public override void _Ready()
        {
            _world = GetNode<WorldMap>("/root/Main/WorldMap");
            _stepGrass = GetNode<AudioStreamPlayer2D>("StepGrass");
            _stepSidewalk = GetNode<AudioStreamPlayer2D>("StepSidewalk");
            _stepAsphalt = GetNode<AudioStreamPlayer2D>("StepAsphalt");
        }

        public override void _PhysicsProcess(double delta)
        {
            float dt = (float)delta;
            Vector2 input = Input.GetVector("move_left", "move_right", "move_up", "move_down");

            float speedPx = SpeedMetersPerSecond * WorldMap.MetersToPixels;
            Vector2 desired = input * speedPx;

            if (input.LengthSquared() > 0.01f)
                _facing = input.Normalized();

            Vector2 posMeters = Position / WorldMap.MetersToPixels;

            // Mover eje por eje para poder "deslizar" contra edificios
            Vector2 newPos = Position;

            Vector2 tryX = new Vector2(Position.X + desired.X * dt, Position.Y);
            if (_world == null || !_world.IsBlocked(tryX / WorldMap.MetersToPixels))
                newPos.X = tryX.X;

            Vector2 tryY = new Vector2(newPos.X, Position.Y + desired.Y * dt);
            if (_world == null || !_world.IsBlocked(tryY / WorldMap.MetersToPixels))
                newPos.Y = tryY.Y;

            Position = newPos;
            QueueRedraw();

            bool isMoving = (newPos - posMeters * WorldMap.MetersToPixels).LengthSquared() > 0.01f;
            if (isMoving)
            {
                _stepTimer -= dt;
                if (_stepTimer <= 0f)
                {
                    PlayFootstep();
                    // intervalo de paso: más rápido cuanto más rápido camina
                    _stepTimer = 0.35f;
                }
            }
            else
            {
                _stepTimer = 0f;
            }
        }

        private void PlayFootstep()
        {
            if (_world == null) return;
            var surface = _world.GetSurfaceAt(Position / WorldMap.MetersToPixels);
            switch (surface)
            {
                case WorldMap.Surface.Grass:
                    _stepGrass?.Play();
                    break;
                case WorldMap.Surface.Sidewalk:
                    _stepSidewalk?.Play();
                    break;
                case WorldMap.Surface.Asphalt:
                    _stepAsphalt?.Play();
                    break;
            }
        }

        public override void _Draw()
        {
            // Cuerpo del jugador
            DrawCircle(Vector2.Zero, 10, new Color(0.9f, 0.3f, 0.25f));
            DrawCircle(Vector2.Zero, 10, new Color(0.1f, 0.1f, 0.1f), false, 1.5f);
            // Indicador de dirección
            DrawLine(Vector2.Zero, _facing * 14, new Color(0.1f, 0.1f, 0.1f), 2);
        }
    }
}
