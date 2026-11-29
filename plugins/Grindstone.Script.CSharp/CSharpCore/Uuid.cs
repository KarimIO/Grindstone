using System.Runtime.InteropServices;

namespace Grindstone {
	[System.Serializable, StructLayout(LayoutKind.Sequential)]
	public struct Uuid {
		#region Properties
		public readonly bool IsValid => a != 0 && b != 0 && c != 0 && d != 0;
		#endregion

		#region Private Fields
		private int a = 0;
		private int b = 0;
		private int c = 0;
		private int d = 0;

		public Uuid() {}
		#endregion

		#region Public Methods
		public static bool operator ==(Uuid a, Uuid b) {
			return Equals(a, b);
		}
		public static bool operator !=(Uuid a, Uuid b) {
			return NotEquals(a, b);
		}
		public static implicit operator bool(Uuid uuid) {
			return uuid.IsValid;
		}

		private static bool Equals(Uuid a, Uuid b) {
			return (a.a == b.a) && (a.b == b.b) && (a.c == b.c) && (a.d == b.d);
		}
		private static bool NotEquals(Uuid foo, Uuid fooB) {
			return !Equals(foo, fooB);
		}

		public readonly override bool Equals(object? obj) {
			if (obj == null) return false;
			if (obj.GetType() != typeof(Uuid)) return false;
			return Equals(this, obj);
		}

		public readonly override int GetHashCode() {
			return HashCode.Combine(a, b, c, d);
		}
        #endregion
	}
}
