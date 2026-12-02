using System.Runtime.InteropServices;

namespace Grindstone {
	[System.Serializable, StructLayout(LayoutKind.Sequential)]
	public struct OneShotHandle {
		UIntPtr index;
		UIntPtr generation;
	}

	[System.Serializable]
	public struct AudioSourceComponent {
		public static string NativeComponentName => "AudioSource";

		public void Play() {
			AudioSourceComponentPlay(ref this);
		}
		public void Pause() {
			AudioSourceComponentPause(ref this);
		}
		public void Stop() {
			AudioSourceComponentStop(ref this);
		}
		
		public static Grindstone.OneShotHandle PlayOneShot(
			Grindstone.AssetReference<int> audioClip,
			Grindstone.Math.Float3 position,
			float volume = 1.0f,
			float pitch = 1.0f
		)
		{
			return CreateOneShot(audioClip, position, volume, pitch);
		}

		#region DllImports

		[DllImport("PluginAudioOpenAL")]
		static extern void AudioSourceComponentPlay(ref AudioSourceComponent comp);

		[DllImport("PluginAudioOpenAL")]
		static extern void AudioSourceComponentPause(ref AudioSourceComponent comp);

		[DllImport("PluginAudioOpenAL")]
		static extern void AudioSourceComponentStop(ref AudioSourceComponent comp);
		
		[DllImport("PluginAudioOpenAL")]
		static extern Grindstone.OneShotHandle CreateOneShot(
			Grindstone.AssetReference<int> audioClip,
			Grindstone.Math.Float3 position,
			float volume = 1.0f,
			float pitch = 1.0f
		);
		#endregion
	}
}
